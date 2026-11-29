#include "native_menu.h"
#include "f8_activity.h"
#include "menu_panel.h"
#include "input_gate.h"
#include "on_foot_hud.h"
#include "on_foot_hud_core.h"
#include "../common/frame_flag.h"
#include "../common/native_f8_frame.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <wrl/client.h>

namespace {
struct State {
  ID3D11Device* device = nullptr; // NativeRenderBinding retains it through close
  DWORD thread = 0;
  uint64_t generation = 0, referenceGeneration = 0;
  float head[12]{}, eyes[2][12]{}, frusta[2][4]{};
  bool active = false, pose = false;
  // Written only by the serialized XR owner after acquire (except initial
  // values). The pool never recycles a context during the DLL's lifetime.
  XrSession f8Session = XR_NULL_HANDLE;
  uint64_t f8Generation = 0, f8Logical = 0, f8Revision = 0;
  bool f8Blocking = false;
};
// Retain CPU contexts for the module's bounded 16 Init attempts. A stale table
// cannot address a new generation. One lock fences admission/callbacks/close.
State pool[16];
unsigned used = 0;
State* current = nullptr;
std::mutex mutex;
std::atomic<bool> available{false};
std::atomic<bool> active{false};
std::atomic<uint64_t> revision{0};
std::atomic<uint64_t> sessionId{0};   // bumped at every acquire and every close of an active session
std::atomic<State*> f8Owner{nullptr};
thread_local EdvrF8Frame f8Frame{};
thread_local uint64_t f8PoseEpoch = 0;
thread_local bool f8FrameHasMenuImage = false;

void WINAPI frameAck(void* context, XrSession session, XrTime time, bool f8InEyes) {
  f8Frame = {};
  if (!session || time <= 0) return;
  auto* s = f8Owner.load(std::memory_order_acquire);
  if (!s || s != context) return;
  const auto poseEpoch = revision.load(std::memory_order_acquire);
  // A retained eye image can confirm F8 even before tracking recovers.
  if (!f8InEyes && !available.load(std::memory_order_acquire)) return;
  if (s->f8Session && s->f8Session != session) return;
  s->f8Session = session;
  const auto logical = edvr::f8Activity.read();
  const bool blocking = (logical & 1u) || f8InEyes;
  if (s->f8Revision) {
    s->f8Revision += (logical >> 1) - (s->f8Logical >> 1);
    if (blocking != s->f8Blocking && !((logical ^ s->f8Logical) & 1u)) ++s->f8Revision;
  } else {
    // The initial marker was recorded at acquire, so even changes before
    // the first pose/frame are included.
    s->f8Revision = 1 + (logical >> 1) - (s->f8Logical >> 1);
  }
  s->f8Logical = logical;
  s->f8Blocking = blocking;
  f8PoseEpoch = poseEpoch;
  f8FrameHasMenuImage = f8InEyes;
  f8Frame = {sizeof(f8Frame), EDVR_F8_FRAME_V1, session, time, s->f8Generation, s->f8Revision,
              blocking ? EDVR_F8_BLOCKING : EDVR_F8_CLOSED, 0};
}
State* identify(void* context) {
  for (unsigned i = 0; i < used; ++i) if (context == &pool[i]) return &pool[i];
  return nullptr;
}
bool finite(const float* p, size_t n) {
  for (size_t i = 0; i < n; ++i) if (!std::isfinite(p[i])) return false;
  return true;
}
bool rigid(const float* p) {
  if (!finite(p, 12)) return false;
  for (int a = 0; a < 3; ++a) for (int b = a; b < 3; ++b) {
    float dot = 0;
    for (int c = 0; c < 3; ++c) dot += p[a*4+c]*p[b*4+c];
    if (std::fabs(dot - (a == b ? 1.f : 0.f)) > .001f) return false;
  }
  const float determinant = p[0]*(p[5]*p[10]-p[6]*p[9]) - p[1]*(p[4]*p[10]-p[6]*p[8]) + p[2]*(p[4]*p[9]-p[5]*p[8]);
  return std::fabs(determinant - 1.f) <= .002f;
}
bool frustum(const float* p) { return finite(p, 4) && p[0] < p[1] && p[2] < p[3]; }
void invalidate(State& s) {
  const bool wasValid = s.pose;
  s.pose = false;
  if (current == &s) {
    if (wasValid) revision.fetch_add(1, std::memory_order_release);
    available.store(false, std::memory_order_release);
    edvr::setMenuVisible(0.f); edvr::inputGateSetPrivate(false);
  }
}
bool sameDevice(ID3D11Device* expected, ID3D11Texture2D* source) {
  Microsoft::WRL::ComPtr<ID3D11Device> owner; source->GetDevice(&owner);
  Microsoft::WRL::ComPtr<IUnknown> a, b;
  return expected && owner && SUCCEEDED(expected->QueryInterface(IID_PPV_ARGS(&a))) &&
      SUCCEEDED(owner->QueryInterface(IID_PPV_ARGS(&b))) && a.Get() == b.Get();
}
HRESULT WINAPI publish(void* context, const float* head, const float (*eyes)[12],
    const float (*frusta)[4], uint64_t generation, uint64_t referenceGeneration) {
  std::lock_guard<std::mutex> lock(mutex);
  auto* s = identify(context);
  if (!s || !s->active || s != current || generation != s->generation) return E_INVALIDARG;
  if (!head && !eyes && !frusta && !referenceGeneration) { invalidate(*s); return S_OK; }
  if (GetCurrentThreadId() != s->thread) return E_INVALIDARG;
  if (!head || !eyes || !frusta || !referenceGeneration || !rigid(head) || !rigid(eyes[0]) ||
      !rigid(eyes[1]) || !frustum(frusta[0]) || !frustum(frusta[1])) {
    invalidate(*s); return E_INVALIDARG;
  }
  if (s->referenceGeneration && s->referenceGeneration != referenceGeneration) invalidate(*s);
  std::memcpy(s->head, head, sizeof(s->head)); std::memcpy(s->eyes, eyes, sizeof(s->eyes));
  std::memcpy(s->frusta, frusta, sizeof(s->frusta));
  s->referenceGeneration = referenceGeneration; s->pose = true;
  edvr::publishHeadPose(head); available.store(true, std::memory_order_release);
  return S_OK;
}
void headLockAnchor(const float head[12], float yaw, float pitch, float out[12]) {
  const float y = -yaw*.0174532925199433f, p = pitch*.0174532925199433f;
  const float cy = std::cos(y), sy = std::sin(y), cp = std::cos(p), sp = std::sin(p);
  const float r[9] = {cy, sy*sp, sy*cp, 0, cp, -sp, -sy, cy*sp, cy*cp};
  for (int row = 0; row < 3; ++row) {
    for (int col = 0; col < 3; ++col) out[row*4+col] = head[row*4]*r[col] + head[row*4+1]*r[3+col] + head[row*4+2]*r[6+col];
    out[row*4+3] = head[row*4+3];
  }
}
HRESULT WINAPI treatTagged(void* context, uint32_t eye, ID3D11Texture2D* source,
    const float* box, ID3D11Texture2D** output, float* outBox, bool* f8) {
  if (f8) *f8 = false;
  if (output) *output = nullptr;
  if (outBox) std::memset(outBox, 0, sizeof(float)*4);
  std::lock_guard<std::mutex> lock(mutex);
  auto* s = identify(context);
  if (!s || !s->active || s != current || GetCurrentThreadId() != s->thread || eye > 1 ||
      !source || !output || !outBox || !s->pose) return E_INVALIDARG;
  if (box) {
    if (!finite(box, 4) || box[0] == box[2] || box[1] == box[3]) return E_INVALIDARG;
    for (unsigned i = 0; i < 4; ++i) if (box[i] < 0 || box[i] > 1) return E_INVALIDARG;
  }
  if (!sameDevice(s->device, source)) return E_INVALIDARG;
  D3D11_TEXTURE2D_DESC desc{}; source->GetDesc(&desc);
  if (!desc.Width || !desc.Height || desc.ArraySize != 1 || desc.MipLevels != 1 ||
      desc.SampleDesc.Count != 1 || desc.SampleDesc.Quality || desc.Usage != D3D11_USAGE_DEFAULT ||
      desc.CPUAccessFlags) return E_INVALIDARG;
  const auto* eyePose = s->eyes[eye];
  auto toEye = [eyePose](const float* anchor, float* transform) {
    for (int i = 0; i < 3; ++i) {
      for (int j = 0; j < 3; ++j) transform[i*3+j] = anchor[i]*eyePose[j] + anchor[4+i]*eyePose[4+j] + anchor[8+i]*eyePose[8+j];
      transform[9+i] = anchor[i]*(eyePose[3]-anchor[3]) + anchor[4+i]*(eyePose[7]-anchor[7]) + anchor[8+i]*(eyePose[11]-anchor[11]);
    }
  };
  // These signed physical magnitudes also represent an off-centre frustum.
  const float physical[4] = {-s->frusta[eye][0], s->frusta[eye][1], s->frusta[eye][3], -s->frusta[eye][2]};
  struct FrustumScope {
    explicit FrustumScope(const float* value) { edvr::menuPanelSetNativeFrustum(value); }
    ~FrustumScope() { edvr::menuPanelClearNativeFrustum(); }
  } frustumScope(physical);
  // Every treated texture is region-sized and keeps the source's orientation; these bounds say so.
  const bool flipU = box && box[0] > box[2], flipV = box && box[1] > box[3];
  const float treatedBox[4] = {flipU ? 1.f : 0.f, flipV ? 1.f : 0.f, flipU ? 0.f : 1.f, flipV ? 0.f : 1.f};
  auto deliver = [&](ID3D11Texture2D* treated) -> HRESULT {
    if (!treated) return S_FALSE;
    treated->AddRef(); *output = treated;
    std::memcpy(outBox, treatedBox, sizeof(treatedBox));
    return S_OK;
  };
  // EDVRonFOOT: the game's on-foot interface first (on_foot_hud.h), under the menu: the menu below composites over its result. The
  // sheets one by one, each over the one before -- the HUD, then the menus at their places: the anchor (body or head) turned and
  // lowered by placeAnchor, a cylinder round it (the sheet's curve, the arc as the half-width, ofh::halfWidth). A sheet out of this
  // eye's view gives nothing and the next goes over the one before it.
  static_assert(edvr::kMenuSheetLayers == edvr::ofh::kLayers, "menu_panel keeps one set of textures per layer");
  ID3D11Texture2D* hud = nullptr;
  edvr::OnFootHudSheet sheets[edvr::kOnFootHudSheets];
  const int sheetCount = edvr::onFootHudSheetsForEye(s->device, eye, sheets);
  for (int i = 0; i < sheetCount; ++i) {
    const edvr::OnFootHudSheet& sheet = sheets[i];
    float base[12]{}, hudAnchor[12]{}, hudTransform[12]{};
    if (sheet.anchor == 1) edvr::ofh::bodyAnchor(s->head, base);
    else headLockAnchor(s->head, 0, 0, base);
    edvr::ofh::placeAnchor(base, sheet.yawDeg, sheet.downM, hudAnchor);
    toEye(hudAnchor, hudTransform);
    edvr::MenuGeometry g;
    g.dist = edvr::ofh::kDistance; g.curve = sheet.curve; g.halfW = edvr::ofh::halfWidth(sheet.widthDeg);
    g.shift = 0.f; g.alpha = 1.f;
    auto* layered = static_cast<ID3D11Texture2D*>(edvr::menuPanelCompositeSheet(
        sheet.layer, hud ? hud : source, int(eye), hud ? treatedBox : box, hudTransform, sheet.srv, sheet.aspect, g));
    if (layered) hud = layered;
  }
  ID3D11Texture2D* menuSource = hud ? hud : source;
  const float* menuBox = hud ? treatedBox : box;
  float alpha = 0; uint32_t stamp = 0;
  if (!edvr::menuVisible(&alpha, &stamp) || alpha <= 0.f) return deliver(hud);
  float anchor[12]{}, yaw = 0, pitch = 0;
  if (edvr::menuHeadLock(&yaw, &pitch)) {
    if (!std::isfinite(yaw) || !std::isfinite(pitch)) return E_INVALIDARG;
    headLockAnchor(s->head, yaw, pitch, anchor);
  } else if (!edvr::menuAnchor(anchor, nullptr)) return deliver(hud);
  if (!rigid(anchor)) return E_INVALIDARG;
  float transform[12]{};
  toEye(anchor, transform);
  auto* treated = static_cast<ID3D11Texture2D*>(edvr::menuPanelCompositeNative(menuSource, int(eye), menuBox, transform, f8));
  return deliver(treated ? treated : hud);
}
HRESULT WINAPI treat(void* context, uint32_t eye, ID3D11Texture2D* source,
    const float* box, ID3D11Texture2D** output, float* outBox) {
  return treatTagged(context, eye, source, box, output, outBox, nullptr);
}
HRESULT WINAPI close(void* context) {
  std::lock_guard<std::mutex> lock(mutex);
  auto* s = identify(context);
  if (!s) return E_INVALIDARG;
  if (!s->active) return S_FALSE;
  f8Owner.store(nullptr, std::memory_order_release);
  invalidate(*s); s->active = false; s->device = nullptr;
  active.store(false, std::memory_order_release);
  sessionId.fetch_add(1, std::memory_order_release);
  if (current == s) current = nullptr;
  return S_OK;
}
}

bool nativeMenuAvailable() { return available.load(std::memory_order_acquire); }
bool nativeMenuActive() { return active.load(std::memory_order_acquire); }
uint64_t nativeMenuRevision() { return revision.load(std::memory_order_acquire); }
uint64_t nativeMenuSessionId() { return sessionId.load(std::memory_order_acquire); }
bool nativeMenuEyePoses(float out[2][12]) {
  std::lock_guard<std::mutex> lock(mutex);
  if (!out || !current || !current->active || !current->pose) return false;
  std::memcpy(out, current->eyes, sizeof(current->eyes));
  return true;
}
extern "C" HRESULT WINAPI edvrAcquireNativeMenu(const EdvrNativeMenuRequest* request, EdvrNativeMenuTable* table) {
  if (!table) return E_INVALIDARG;
  const bool v2 = table->version == EDVR_NATIVE_MENU_VERSION_2 && table->size == sizeof(EdvrNativeMenuTableV2);
  if (!v2 && (table->version != EDVR_NATIVE_MENU_VERSION_1 || table->size != sizeof(*table))) return E_INVALIDARG;
  const auto size = table->size, version = table->version;
  auto* extended = v2 ? reinterpret_cast<EdvrNativeMenuTableV2*>(table) : nullptr;
  if (extended) *extended = {};
  *table = {size, version};
  if (!request || request->size != sizeof(*request) || request->version != version ||
      !request->gameDevice || !request->generation) return E_INVALIDARG;
  std::lock_guard<std::mutex> lock(mutex);
  if (current || used == _countof(pool)) return E_PENDING;
  auto& s = pool[used++]; s.device = request->gameDevice; s.thread = GetCurrentThreadId();
  s.generation = request->generation; s.active = true; current = &s;
  active.store(true, std::memory_order_release);
  s.f8Generation = sessionId.fetch_add(1, std::memory_order_release) + 1;
  s.f8Logical = edvr::f8Activity.read();
  f8Owner.store(&s, std::memory_order_release);
  table->context = &s; table->publishPose = publish; table->treatEye = treat; table->close = close;
  if (extended) {
    extended->treatEyeTagged = treatTagged; extended->frameAck = frameAck;
  }
  return S_OK;
}

extern "C" uint32_t XRAPI_CALL edvrQueryF8Frame(XrSession session, XrTime time, EdvrF8Frame* out) {
  if (!out || out->size != sizeof(*out) || out->version != EDVR_F8_FRAME_V1 ||
      !f8Frame.generation || f8Frame.session != session || f8Frame.displayTime != time ||
      (!f8FrameHasMenuImage && !available.load(std::memory_order_acquire)) ||
      f8Frame.generation != sessionId.load(std::memory_order_acquire) ||
      f8PoseEpoch != revision.load(std::memory_order_acquire)) return 0;
  *out = f8Frame;
  return 1;
}
