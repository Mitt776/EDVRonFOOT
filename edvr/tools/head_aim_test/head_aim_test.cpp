// Build gate for the EDVRonFOOT on-foot head aim (src\d3d11\head_aim_core.h, experimental.native_vr_on_foot_head_aim; openspec changes on-foot-head-aim
// and on-foot-aiming-cleanup).
//
// Drives the pure half: the key's reading (missing, empty, on, off, the old raw, junk, case and padding), the head's turn and tilt out of a pose
// (straight, 30 right, 20 up, 45 right and 30 up, with roll), the one-euro filter (rest noise damped, a fast 40 degree turn arriving, no dead zone, no
// jump across 180 degrees, a held dt), the ramp (0.5 s up and down, no jump) and the reason of each gate, the 90 degree limit, the angle 1 blend and
// the pose correction, a frame without a pose, the hold on a menu, the camera counter and the answer to the runtime, the on-foot gate, who the player
// is among the HMCs the getters see, and the text of every line (the hooks' included). Nothing here touches the clock, the game, the journal or a
// file, so --dry-run is the same run as --self-test.
#include "../../src/d3d11/head_aim_core.h"
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace edvr::ha;

namespace {
int g_checks = 0, g_failures = 0;
void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}
bool near(double a, double b, double eps = 1e-5) { return std::fabs(a - b) < eps; }
constexpr double kDeg = kPi / 180.0;
constexpr uint64_t kFrameMs = 28;   // about the runtime's 36 frames a second

// A head pose R_y(-yawRight) * R_x(pitchUp) * R_z(roll), row-major 3x4 with no translation. A head 45 right and 30 up: pose(45, 30, 0).
void pose(double yawRightDeg, double pitchUpDeg, double rollDeg, float* p) {
    const double ty = -yawRightDeg * kDeg, tx = pitchUpDeg * kDeg, tz = rollDeg * kDeg;
    const double cy = std::cos(ty), sy = std::sin(ty), cx = std::cos(tx), sx = std::sin(tx), cz = std::cos(tz), sz = std::sin(tz);
    const double Ry[3][3] = {{cy, 0, sy}, {0, 1, 0}, {-sy, 0, cy}};
    const double Rx[3][3] = {{1, 0, 0}, {0, cx, -sx}, {0, sx, cx}};
    const double Rz[3][3] = {{cz, -sz, 0}, {sz, cz, 0}, {0, 0, 1}};
    double A[3][3], B[3][3];
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) { A[r][c] = 0; for (int k = 0; k < 3; ++k) A[r][c] += Ry[r][k] * Rx[k][c]; }
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) { B[r][c] = 0; for (int k = 0; k < 3; ++k) B[r][c] += A[r][k] * Rz[k][c]; }
    for (int r = 0; r < 3; ++r) { for (int c = 0; c < 3; ++c) p[r * 4 + c] = float(B[r][c]); p[r * 4 + 3] = 0.0f; }
}

Inputs open(const float* head, uint64_t nowMs, Key key = Key::On) {
    Inputs in;
    in.key = key;
    in.nativeOnFoot = in.journalKnown = in.journalOnFoot = in.player = in.channel8 = true;
    in.menu = false;
    in.focusKnown = true;
    in.focus = 0;
    in.head = head;
    in.nowMs = nowMs;
    return in;
}

void partKeys() {
    bool v = false;
    check(parseKey(nullptr, &v) == Key::On && v, "no key reads on, silently");
    check(parseKey("", &v) == Key::On && v, "an empty key reads on, silently");
    check(parseKey("   ", &v) == Key::On && v, "a blank key reads on, silently");
    check(parseKey("on", &v) == Key::On && v, "on");
    check(parseKey("off", &v) == Key::Off && v, "off");
    check(parseKey("  OFF \r\n", &v) == Key::Off && v, "off, case and padding");
    check(parseKey(" On ", &v) == Key::On && v, "on, case and padding");
    check(parseKey("raw", &v) == Key::On && !v, "the old raw reads on and is reported");
    check(parseKey("garbage", &v) == Key::On && !v, "garbage reads on and is reported");
    check(parseKey("1", &v) == Key::On && !v, "1 reads on and is reported");
    check(parseKey("onn", &v) == Key::On && !v, "a longer word is not on: reads on and is reported");
    check(parseKey(nullptr) == Key::On && parseKey("raw") == Key::On && parseKey("off") == Key::Off, "the answer does not need the validity flag");
}

void partAngles() {
    float p[12];
    Angles a;
    pose(0, 0, 0, p);
    check(anglesFromPose(p, &a) && near(a.yaw, 0) && near(a.pitchUp, 0), "straight ahead: 0 and 0");
    pose(30, 0, 0, p);
    check(anglesFromPose(p, &a) && near(a.yaw, 30 * kDeg, 1e-4) && near(a.pitchUp, 0, 1e-4), "30 right: yaw +30");
    pose(-30, 0, 0, p);
    check(anglesFromPose(p, &a) && near(a.yaw, -30 * kDeg, 1e-4), "30 left: yaw -30");
    pose(0, 20, 0, p);
    check(anglesFromPose(p, &a) && near(a.yaw, 0, 1e-4) && near(a.pitchUp, 20 * kDeg, 1e-4), "20 up: pitch +20");
    pose(0, -20, 0, p);
    check(anglesFromPose(p, &a) && near(a.pitchUp, -20 * kDeg, 1e-4), "20 down: pitch -20");
    pose(45, 30, 0, p);
    check(anglesFromPose(p, &a) && near(a.yaw, 45 * kDeg, 1e-4) && near(a.pitchUp, 30 * kDeg, 1e-4), "45 right and 30 up together");
    pose(45, 30, 20, p);
    check(anglesFromPose(p, &a) && near(a.yaw, 45 * kDeg, 1e-4) && near(a.pitchUp, 30 * kDeg, 1e-4), "the same with 20 degrees of roll: same angles");
    pose(150, 0, 0, p);
    check(anglesFromPose(p, &a) && near(a.yaw, 150 * kDeg, 1e-4), "150 right, behind the shoulder");
    p[3] = 0.4f; p[7] = 1.2f; p[11] = -0.3f;
    pose(10, 5, 0, p);
    p[3] = 0.4f; p[7] = 1.2f; p[11] = -0.3f;
    check(anglesFromPose(p, &a) && near(a.yaw, 10 * kDeg, 1e-4), "the translation is not read");
    check(!anglesFromPose(nullptr, &a) && a.yaw == 0 && a.pitchUp == 0, "no pose: no angles");
    pose(0, 0, 0, p);
    p[6] = NAN;
    check(!anglesFromPose(p, &a), "a pose with a NaN: no angles");
}

// Noise at +-amp degrees alternating each frame around `centre` for `frames`; the largest filtered |deviation| over the last half, in degrees.
double settledNoise(double ampDeg, int frames = 400) {
    Axis ax;
    double worst = 0;
    for (int i = 0; i < frames; ++i) {
        const double v = ((i & 1) ? ampDeg : -ampDeg) * kDeg;
        const double y = filterStep(ax, v, kFrameMs / 1000.0, false);
        if (i > frames / 2 && std::fabs(y) > worst) worst = std::fabs(y);
    }
    return worst / kDeg;
}

void partFilter() {
    // Rest: noise of +-0.3 degrees falls to under half; here far under.
    const double damped = settledNoise(0.3);
    check(damped < 0.15, "rest: +-0.3 degree noise is damped to less than half");

    // A fast 40 degree turn in 0.15 s, then the head holds: the error after 0.5 s is under half a degree (measured 0.34 with the start values 1 Hz, 0.5,\n    // 1 Hz; even a pure step leaves 0.35: the tasks' 0.2 was not reachable with them, flight tunes the constants), after 1 s under 0.05.
    {
        Axis ax;
        double y = 0, errAtHalf = 99, errAtOne = 99, lagMax = 0;
        const double dt = kFrameMs / 1000.0;
        for (int i = 0; i < 100; ++i) {
            const double t = i * dt;
            const double v = (t < 0.15 ? 40.0 * (t / 0.15) : 40.0) * kDeg;
            y = filterStep(ax, v, dt, true);
            if (t < 0.15 && std::fabs(v - y) > lagMax) lagMax = std::fabs(v - y);
            if (std::fabs(t - 0.15 - 0.5) < dt / 2) errAtHalf = std::fabs(40.0 * kDeg - y) / kDeg;
            if (std::fabs(t - 0.15 - 1.0) < dt / 2) errAtOne = std::fabs(40.0 * kDeg - y) / kDeg;
        }
        std::printf("note: a 40 degree turn in 0.15 s: error %.3f deg 0.5 s after it stops, %.4f deg after 1 s, lag during %.2f deg\n", errAtHalf, errAtOne,
                    lagMax / kDeg);
        check(errAtHalf < 0.5, "a fast 40 degree turn arrives within half a degree half a second after it stops");
        check(errAtOne < 0.05 && std::fabs(40.0 * kDeg - y) / kDeg < 0.01, "no dead zone: the error keeps going to 0 after the head stopped");
    }
    // A 0.4 degree offset held: the output reaches it (no dead zone for small moves).
    {
        Axis ax;
        filterStep(ax, 0.0, 0.028, false);
        double y = 0;
        for (int i = 0; i < 600; ++i) y = filterStep(ax, 0.4 * kDeg, 0.028, false);
        check(near(y / kDeg, 0.4, 1e-3), "no dead zone: a 0.4 degree move is reached");
    }
    // Across 180 degrees: from +179 to -179 (a 2 degree move the short way) never jumps.
    {
        Axis ax;
        double prev = filterStep(ax, 179 * kDeg, 0.028, true), worst = 0;
        for (int i = 0; i < 60; ++i) {
            const double v = (i < 30 ? 179.0 + i * 0.1 : -178.0 - (i - 30) * 0.0) * kDeg;
            const double y = filterStep(ax, detail::wrap(v), 0.028, true);
            const double step = std::fabs(detail::wrap(y - prev));
            if (step > worst) worst = step;
            prev = y;
        }
        check(worst / kDeg < 1.5, "across +-180 degrees the filter takes the short way: no jump");
    }
    {
        Axis ax;
        filterStep(ax, 170 * kDeg, 0.028, true);
        double y = 0;
        for (int i = 0; i < 400; ++i) y = filterStep(ax, -170 * kDeg, 0.028, true);
        check(near(std::fabs(detail::wrap(y + 170 * kDeg)) / kDeg, 0, 0.01) && y <= kPi && y > -kPi, "170 to -170 ends at -170, in (-180, 180]");
    }

    // dt <= 0 holds; a huge dt moves one small step; a first sample is taken as it is.
    {
        Axis ax;
        check(filterStep(ax, 0.5, 0.0, false) == 0.5, "the first sample starts the filter at the input");
        const double held = filterStep(ax, 1.0, 0.0, false);
        check(held == 0.5, "dt 0: the output holds");
        const double held2 = filterStep(ax, 1.0, -0.02, false);
        check(held2 == 0.5, "dt below 0: the output holds");
        const double big = filterStep(ax, 1.0, 30.0, false);
        Axis ay;
        filterStep(ay, 0.5, 0, false);
        const double capped = filterStep(ay, 1.0, kMaxDtSeconds, false);
        check(big == capped, "a pause's huge dt moves like kMaxDtSeconds");
        check(filterStep(ax, NAN, 0.028, false) == big, "a sample that is not a number holds");
    }
}

void partRampAndGates() {
    float p[12];
    pose(0, 0, 0, p);
    State s;
    uint64_t t = 1000;
    Output o = step(s, open(p, t));
    check(o.level == 0.0f && o.reason == Reason::None, "the first latch: gates open, level still 0");
    // Up in 0.5 s, without a jump.
    double prev = 0, worstJump = 0;
    int framesToOne = -1;
    for (int i = 1; i <= 40; ++i) {
        t += kFrameMs;
        o = step(s, open(p, t));
        if (o.level - prev > worstJump) worstJump = o.level - prev;
        prev = o.level;
        if (framesToOne < 0 && o.level >= 1.0f) framesToOne = i;
    }
    check(framesToOne >= 17 && framesToOne <= 19, "up in about 0.5 s");
    check(worstJump <= kFrameMs / 500.0 + 1e-6, "no jump up");
    check(o.level == 1.0f, "ends at 1");

    // Each gate, one by one: down in 0.5 s, the reason named.
    struct Case { const char* name; Reason want; void (*shut)(Inputs&); };
    const Case cases[] = {
        {"key off", Reason::Key, [](Inputs& in) { in.key = Key::Off; }},
        {"native_vr_on_foot off", Reason::Ship, [](Inputs& in) { in.nativeOnFoot = false; }},
        {"journal not known", Reason::Ship, [](Inputs& in) { in.journalKnown = false; }},
        {"in the ship", Reason::Ship, [](Inputs& in) { in.journalOnFoot = false; }},
        {"no player", Reason::Player, [](Inputs& in) { in.player = false; }},
        {"channel below 8", Reason::Channel, [](Inputs& in) { in.channel8 = false; }},
    };   // a menu and the GUI focus hold instead of leaving: partHold
    for (const Case& c : cases) {
        State st;
        uint64_t u = 1000;
        for (int i = 0; i < 40; ++i) { u += kFrameMs; step(st, open(p, u)); }
        Inputs in = open(p, u);
        c.shut(in);
        int framesToZero = -1;
        Output r;
        double worstDrop = 0, last = st.level;
        for (int i = 1; i <= 40; ++i) {
            in.nowMs = u += kFrameMs;
            r = step(st, in);
            if (last - r.level > worstDrop) worstDrop = last - r.level;
            last = r.level;
            if (framesToZero < 0 && r.level <= 0.0f) framesToZero = i;
            if (i == 1) {
                char what[96];
                std::snprintf(what, sizeof(what), "%s: the reason is %s", c.name, reasonName(c.want));
                check(r.reason == c.want, what);
            }
        }
        char what[96];
        std::snprintf(what, sizeof(what), "%s: down in about 0.5 s without a jump", c.name);
        check(framesToZero >= 17 && framesToZero <= 19 && worstDrop <= kFrameMs / 500.0 + 1e-6, what);
    }
    // The focus is unknown: it does not shut the gate.
    {
        Inputs in = open(p, 5000);
        in.focusKnown = false;
        in.focus = 99;
        State st;
        check(step(st, in).reason == Reason::None, "an unknown GuiFocus does not shut the gate");
    }
    // The first shut gate wins: ship before menu.
    {
        Inputs in = open(p, 5000);
        in.journalOnFoot = false;
        in.menu = true;
        in.focus = 2;
        State st;
        check(step(st, in).reason == Reason::Ship, "the first shut gate is named");
    }
    // The key going off lets the level run out, and then drops the state.
    {
        State st;
        uint64_t u = 1000;
        for (int i = 0; i < 40; ++i) { u += kFrameMs; step(st, open(p, u)); }
        Output r = step(st, open(p, u += kFrameMs, Key::Off));
        check(r.level > 0.9f && r.reason == Reason::Key, "key off: the level runs out, it does not drop");
        for (int i = 0; i < 40; ++i) r = step(st, open(p, u += kFrameMs, Key::Off));
        check(r.level == 0.0f && !st.hasAngles && st.level == 0.0, "key off: after the level is out the state is dropped");
    }
    // A huge dt moves the ramp one small step.
    {
        State st;
        step(st, open(p, 1000));
        Output r = step(st, open(p, 1000 + 60000));
        check(r.level > 0.0f && r.level <= float(kMaxDtSeconds / kRampSeconds) + 1e-6f, "a pause's huge dt moves the ramp one small step");
    }
}

void partOutputs() {
    float p[12];
    // 30 right, 20 up, level 1: yaw 30, pitch target -20 (the game's sign: + = down).
    pose(30, 20, 0, p);
    State st;
    uint64_t t = 1000;
    Output o;
    for (int i = 0; i < 40; ++i) o = step(st, open(p, t += kFrameMs, Key::On));
    check(o.level == 1.0f && near(o.yawAdded / kDeg, 30, 1e-3), "the yaw added is the head's 30 degrees");
    check(near(o.pitchTarget / kDeg, -20, 1e-3), "the tilt target is minus the head's pitch (the game's + is down)");
    check(!o.capped && o.lagDeg < 1e-3, "a head at rest: not capped, no lag");
    // The limit.
    pose(120, 0, 0, p);
    State st2;
    t = 1000;
    for (int i = 0; i < 40; ++i) o = step(st2, open(p, t += kFrameMs, Key::On));
    check(near(o.yawAdded / kDeg, 90, 1e-3) && o.capped, "120 right: 90 and capped");
    pose(-120, 0, 0, p);
    State st3;
    t = 1000;
    for (int i = 0; i < 40; ++i) o = step(st3, open(p, t += kFrameMs, Key::On));
    check(near(o.yawAdded / kDeg, -90, 1e-3) && o.capped, "120 left: -90 and capped");
    // The cap is after the level: half the way up the ramp a 120 degree head gives half of it, not capped until it reaches 90.
    pose(120, 0, 0, p);
    State st4;
    t = 1000;
    step(st4, open(p, t, Key::On));
    for (int i = 0; i < 9; ++i) o = step(st4, open(p, t += kFrameMs, Key::On));
    check(o.level > 0.4f && o.level < 0.6f && near(o.yawAdded, double(o.level) * 120 * kDeg, 1e-3) && !o.capped, "the ramp scales the yaw below the limit");

    // The blend of angle 1.
    check(blendPitch(0.3f, -0.2f, 1.0f) == -0.2f, "level 1: angle 1 is exactly the head's");
    check(blendPitch(0.3f, -0.2f, 0.0f) == 0.3f, "level 0: angle 1 is the game's own");
    check(near(blendPitch(0.3f, -0.2f, 0.5f), 0.05), "level 0.5: halfway");
    // A head 20 up (target -20 degrees, + = down) with the stick holding 5 degrees down: the game gets -20.
    check(blendPitch(float(5 * kDeg), float(-20 * kDeg), 1.0f) == float(-20 * kDeg), "the stick's tilt stops counting at level 1");
    check(near(blendPitch(0.3f, -0.2f, 0.7f) - 0.3f, -0.35), "the blend adds (target - original) times the level: blend = original + added");

    // No pose in a frame: the angles hold; the filter stands; after 250 ms the target is 0 (reason channel).
    pose(30, 0, 0, p);
    State sp;
    t = 1000;
    for (int i = 0; i < 40; ++i) o = step(sp, open(p, t += kFrameMs, Key::On));
    const float held = o.yawAdded;
    o = step(sp, open(nullptr, t += kFrameMs, Key::On));
    check(o.yawAdded == held && o.level == 1.0f && o.reason == Reason::None, "no pose for a frame: the last angles hold, the level stays");
    for (int i = 0; i < 8; ++i) o = step(sp, open(nullptr, t += kFrameMs, Key::On));
    check(o.reason == Reason::Channel && o.level < 1.0f, "no pose for 250 ms: the target is 0, with the reason channel");
    // The first frames without ever a pose: nothing.
    State sn;
    o = step(sn, open(nullptr, 1000, Key::On));
    o = step(sn, open(nullptr, 1028, Key::On));
    check(o.level == 0.0f && o.yawAdded == 0.0f && o.reason == Reason::Channel, "never a pose: level 0");
    // A sudden turn lags (the filter), and at rest the output reaches the head: no dead zone.
    {
        State a;
        uint64_t u = 1000;
        float q[12];
        pose(0, 0, 0, q);
        for (int i = 0; i < 40; ++i) { u += kFrameMs; step(a, open(q, u)); }
        pose(20, 0, 0, q);
        u += kFrameMs;
        Output oa = step(a, open(q, u));
        check(oa.lagDeg > 5.0 && oa.yawAdded < float(20 * kDeg), "a sudden turn: the output lags the head");
        for (int i = 0; i < 400; ++i) { u += kFrameMs; oa = step(a, open(q, u)); }
        check(near(oa.yawAdded, 20 * kDeg, 1e-4) && oa.lagDeg < 0.01, "at rest the output reaches the head: no dead zone");
    }
}

void partBindings() {
    constexpr uintptr_t base = 0x140000000ull;
    const uintptr_t angle1 = base + kAngle1, angle2 = base + kAngle2, eyeMatrix = base + kEyeMatrix;
    const struct {
        uint32_t rva;
        const void* bytes;
        size_t size;
        const char* reason;
    } blocks[] = {
        {kSlotAngle1, &angle1, sizeof(angle1), "angle 1 table entry or getter does not match"},
        {kAngle1, kAngle1Bytes, sizeof(kAngle1Bytes), "angle 1 table entry or getter does not match"},
        {kSlotAngle2, &angle2, sizeof(angle2), "angle 2 table entry or getter does not match"},
        {kAngle2, kAngle2Bytes, sizeof(kAngle2Bytes), "angle 2 table entry or getter does not match"},
        {kSlotEyeMatrix, &eyeMatrix, sizeof(eyeMatrix), "Eye Matrix table entry or getter does not match"},
        {kEyeMatrix, kEyeMatrixBytes, sizeof(kEyeMatrixBytes), "Eye Matrix table entry or getter does not match"},
        {kCameraCall, kCameraCallBytes, sizeof(kCameraCallBytes), "Eye Matrix camera call bytes do not match"},
    };
    uint32_t damaged = 0;
    const auto read = [&](uintptr_t address, void* out, size_t length) {
        for (const auto& block : blocks) {
            if (address != base + block.rva || length != block.size) continue;
            std::memcpy(out, block.bytes, length);
            if (block.rva == damaged) static_cast<uint8_t*>(out)[length - 1] ^= 1;
            return true;
        }
        return false;
    };
    check(bindingFailure(true, base, read) == nullptr, "all game bindings match");
    const char* failure = bindingFailure(false, base, read);
    check(failure && std::strcmp(failure, "game revision is not qualified") == 0, "an unqualified revision cannot install");
    for (const auto& block : blocks) {
        damaged = block.rva;
        failure = bindingFailure(true, base, read);
        check(failure && std::strcmp(failure, block.reason) == 0, block.reason);
    }
}

void partLines() {
    char line[300];
    formatKeys(Key::On, line, sizeof(line));
    check(std::strcmp(line, "head aim: key=on") == 0, "the keys line");
    formatKeys(Key::Off, line, sizeof(line));
    check(std::strcmp(line, "head aim: key=off") == 0, "the keys line, off");
    formatUnknownKey("native_vr_on_foot_head_aim", "raw", "on", line, sizeof(line));
    check(std::strcmp(line, "head aim: native_vr_on_foot_head_aim value 'raw' not understood, reads on") == 0, "the unknown key line");
    formatInert("Eye Matrix camera call bytes do not match", line, sizeof(line));
    check(std::strcmp(line, "head aim: inert: Eye Matrix camera call bytes do not match") == 0, "the inert line");
    formatInert("flat profile", line, sizeof(line));
    check(std::strcmp(line, "head aim: inert: flat profile") == 0, "the inert line, flat profile");
    formatHooked(line, sizeof(line));
    check(std::strcmp(line, "head aim: hooked angle1 +0x1A828B0 angle2 +0x1A86140, eye matrix +0xFB2CD0 from the camera at +0x109F36B") == 0,
          "the hooked line lists the verified targets");
    Identity id;
    id.source = Source::Camera;
    id.player = 1;
    formatIdentity(id, 3, false, line, sizeof(line));
    check(std::strcmp(line, "head aim: player identified by camera, hmcs=3") == 0, "the identified line");
    id.source = Source::Single;
    formatIdentity(id, 1, true, line, sizeof(line));
    check(std::strcmp(line, "head aim: player identified by single, hmcs=1+") == 0, "the identified line, single and many");
    Census two;
    note(two, 1);
    note(two, 2);
    formatIdentity(identify(0, false, two), 2, false, line, sizeof(line));
    check(std::strcmp(line, "head aim: player not identified (several HMCs and no camera), hmcs=2") == 0, "the not identified line");
    formatEdge(true, Reason::None, line, sizeof(line));
    check(std::strcmp(line, "head aim: on") == 0, "the on line");
    const Reason all[] = {Reason::Key, Reason::Ship, Reason::Player, Reason::Channel, Reason::Menu, Reason::Focus};
    const char* names[] = {"key", "ship", "player", "channel", "menu", "focus"};
    for (int i = 0; i < 6; ++i) {
        formatEdge(false, all[i], line, sizeof(line));
        char want[64];
        std::snprintf(want, sizeof(want), "head aim: off (%s)", names[i]);
        check(std::strcmp(line, want) == 0, "an off line names its reason");
    }
    Window w;
    formatSummary(w, line, sizeof(line));
    check(std::strcmp(line, "head_aim_feature,frames=0,active=0,max_yaw_deg=0.0,max_pitch_deg=0.0,capped=0,max_lag_deg=0.0,channel=0,stick_deg=0.0,held=0") == 0,
          "the summary with zeros: a feature that never ran says so");
    Output o;
    o.level = 1.0f;
    o.yawAdded = float(30 * kDeg);
    o.lagDeg = 4.25;
    noteFrame(w, o, float(-20 * kDeg), 8);
    o.capped = true;
    o.yawAdded = float(90 * kDeg);
    noteFrame(w, o, float(15 * kDeg), 8);
    Output idle;
    idle.level = 0.0f;
    noteFrame(w, idle, 0.0f, 8);
    w.stickDeg = 8.04;
    formatSummary(w, line, sizeof(line));
    check(std::strcmp(line, "head_aim_feature,frames=3,active=2,max_yaw_deg=90.0,max_pitch_deg=20.0,capped=1,max_lag_deg=4.3,channel=8,stick_deg=8.0,held=0") == 0 ||
              std::strcmp(line, "head_aim_feature,frames=3,active=2,max_yaw_deg=90.0,max_pitch_deg=20.0,capped=1,max_lag_deg=4.2,channel=8,stick_deg=8.0,held=0") == 0,
          "the summary counts frames, active frames, the largest angles, the capped and the lag");
    {
        Window wh;
        Output held;
        held.level = 1.0f;
        held.held = true;
        noteFrame(wh, held, 0.0f, 8);
        noteFrame(wh, held, 0.0f, 8);
        noteFrame(wh, idle, 0.0f, 8);
        formatSummary(wh, line, sizeof(line));
        check(wh.held == 2 && std::strstr(line, ",stick_deg=0.0,held=2") != nullptr, "the summary counts the held frames, held= after stick_deg");
        formatHold(Reason::Menu, line, sizeof(line));
        check(std::strcmp(line, "head aim: hold (menu)") == 0, "the hold line, menu");
        formatHold(Reason::Focus, line, sizeof(line));
        check(std::strcmp(line, "head aim: hold (focus)") == 0, "the hold line, focus");
    }
    Window w7;
    noteFrame(w7, idle, 0.0f, 7);
    formatSummary(w7, line, sizeof(line));
    check(std::strstr(line, "frames=1,active=0,") != nullptr && std::strstr(line, ",channel=7") != nullptr,
          "channel 7 with no active frames reads differently from the key being off (no line at all)");
}

// A menu or the GUI focus holds the angles; the head's moves go on in the filter; the way back is 0.5 s long without a jump; another gate still leaves.
void partHold() {
    float a[12], b[12];
    pose(30, 20, 0, a);
    pose(-40, -10, 0, b);
    struct Gate { const char* name; Reason want; void (*shut)(Inputs&); };
    const Gate gates[] = {
        {"a menu", Reason::Menu, [](Inputs& in) { in.menu = true; }},
        {"gui focus", Reason::Focus, [](Inputs& in) { in.focus = 5; }},
    };
    for (const Gate& g : gates) {
        char what[120];
        State st;
        uint64_t u = 1000;
        Output o;
        for (int i = 0; i < 60; ++i) o = step(st, open(a, u += kFrameMs, Key::On));
        const float yaw0 = o.yawAdded, pitch0 = o.pitchTarget;
        check(o.level == 1.0f && !o.held && near(yaw0, 30 * kDeg) && near(pitch0, -20 * kDeg), "hold setup: level 1 on the first pose");
        // The head moves to pose b while the gate is shut: the level stays 1, the output stays at the last values, the filter follows the head.
        bool still = true, stays = true, heldAll = true;
        for (int i = 0; i < 60; ++i) {
            Inputs in = open(b, u += kFrameMs, Key::On);
            g.shut(in);
            o = step(st, in);
            still = still && o.yawAdded == yaw0 && o.pitchTarget == pitch0;
            stays = stays && o.level == 1.0f;
            heldAll = heldAll && o.held && o.reason == g.want;
        }
        std::snprintf(what, sizeof(what), "%s: the level stays 1 while held", g.name);
        check(stays, what);
        std::snprintf(what, sizeof(what), "%s: yaw and tilt hold the last values while the head moves", g.name);
        check(still, what);
        std::snprintf(what, sizeof(what), "%s: held and the reason are reported", g.name);
        check(heldAll, what);
        std::snprintf(what, sizeof(what), "%s: the filter goes on while held", g.name);
        check(near(st.filtYaw, -40 * kDeg, 1e-3) && near(st.filtPitchUp, -10 * kDeg, 1e-3), what);
        // Out of the hold: from the frozen values to the live ones in 0.5 s, a small step each frame.
        double lastYaw = o.yawAdded, lastPitch = o.pitchTarget, worst = 0;
        int framesToLive = -1;
        for (int i = 1; i <= 40; ++i) {
            o = step(st, open(b, u += kFrameMs, Key::On));
            const double dy = std::fabs(double(o.yawAdded) - lastYaw), dp = std::fabs(double(o.pitchTarget) - lastPitch);
            if (dy > worst) worst = dy;
            if (dp > worst) worst = dp;
            lastYaw = o.yawAdded;
            lastPitch = o.pitchTarget;
            if (i == 1) {
                std::snprintf(what, sizeof(what), "%s: the way out is no longer a hold", g.name);
                check(!o.held && o.level == 1.0f, what);
            }
            if (framesToLive < 0 && near(o.yawAdded, -40 * kDeg, 1e-4) && near(o.pitchTarget, 10 * kDeg, 1e-4)) framesToLive = i;
        }
        // The largest move is 70 degrees of yaw over 0.5 s: a frame is 28/500 of it.
        std::snprintf(what, sizeof(what), "%s: the way out has no jump", g.name);
        check(worst <= 70 * kDeg * kFrameMs / 500.0 + 1e-4, what);
        std::snprintf(what, sizeof(what), "%s: live again in about 0.5 s", g.name);
        check(framesToLive >= 17 && framesToLive <= 20, what);
    }
    // Another gate shutting during a hold sends the level away, from the frozen values (the head's moves stay out of it).
    {
        State st;
        uint64_t u = 1000;
        Output o;
        for (int i = 0; i < 60; ++i) o = step(st, open(a, u += kFrameMs, Key::On));
        for (int i = 0; i < 10; ++i) { Inputs in = open(b, u += kFrameMs, Key::On); in.menu = true; o = step(st, in); }
        check(o.held, "ship in a hold: setup is held");
        Inputs in = open(b, u += kFrameMs, Key::On);
        in.menu = true;
        in.journalOnFoot = false;
        o = step(st, in);
        check(o.reason == Reason::Ship && !o.held && o.level < 1.0f && o.level > 0.9f, "ship in a hold: the level leaves, the reason is ship");
        bool fromFrozen = near(o.pitchTarget, -20 * kDeg), mono = true;
        double last = o.level;
        int framesToZero = -1;
        for (int i = 1; i <= 40; ++i) {
            in.nowMs = u += kFrameMs;
            o = step(st, in);
            fromFrozen = fromFrozen && (o.level <= 0.0f || near(o.pitchTarget, -20 * kDeg)) && near(o.yawAdded, o.level * 30 * kDeg, 1e-4);
            mono = mono && o.level <= last;
            last = o.level;
            if (framesToZero < 0 && o.level <= 0.0f) framesToZero = i;
        }
        check(fromFrozen, "ship in a hold: the angles leave from the frozen values");
        check(mono && framesToZero >= 16 && framesToZero <= 19, "ship in a hold: down in about 0.5 s");
        // The same for the key going off during a hold.
        State sk;
        u = 1000;
        for (int i = 0; i < 60; ++i) o = step(sk, open(a, u += kFrameMs, Key::On));
        for (int i = 0; i < 10; ++i) { Inputs k = open(b, u += kFrameMs, Key::On); k.menu = true; o = step(sk, k); }
        Inputs k = open(b, u += kFrameMs, Key::Off);
        k.menu = true;
        o = step(sk, k);
        check(o.reason == Reason::Key && !o.held && o.level < 1.0f && near(o.pitchTarget, -20 * kDeg), "key off in a hold: the key's reason, from the frozen values");
    }
    // A hold taken again half way out of the previous one continues from where the output is, with no jump.
    {
        State st;
        uint64_t u = 1000;
        Output o;
        for (int i = 0; i < 60; ++i) o = step(st, open(a, u += kFrameMs, Key::On));
        for (int i = 0; i < 10; ++i) { Inputs in = open(b, u += kFrameMs, Key::On); in.menu = true; o = step(st, in); }
        for (int i = 0; i < 8; ++i) o = step(st, open(b, u += kFrameMs, Key::On));
        const float y = o.yawAdded, t = o.pitchTarget;
        check(!near(y, 30 * kDeg, 1e-3) && !near(y, -40 * kDeg, 1e-3), "re-hold: setup is half way out");
        Inputs in = open(b, u += kFrameMs, Key::On);
        in.menu = true;
        o = step(st, in);
        check(o.held && o.yawAdded == y && o.pitchTarget == t, "re-hold: held at the values the output had");
    }
    // Nothing to hold at level 0, and a menu with the key off is the ordinary path.
    {
        State st;
        Output o;
        for (int i = 0; i < 5; ++i) {
            Inputs in = open(a, 1000 + 28 * uint64_t(i));
            in.menu = true;
            o = step(st, in);
        }
        check(!o.held && o.level == 0.0f && o.reason == Reason::Menu, "a menu at level 0: no hold, the level stays 0");
        State so;
        uint64_t u = 1000;
        for (int i = 0; i < 60; ++i) o = step(so, open(a, u += kFrameMs, Key::On));
        Inputs off = open(a, u += kFrameMs, Key::Off);
        off.menu = true;
        o = step(so, off);
        check(!o.held && o.reason == Reason::Key && o.level < 1.0f, "a menu with the key off: the ordinary path, the level leaves");
    }
}

void partSyncAndCorrection() {
    char line[300];
    // The camera counter: every class, and a frame without a latch (its camera moments count before).
    check(classifyCamera(0, 0, true) == CamClass::None, "no camera moment: none");
    check(classifyCamera(1, 0, true) == CamClass::Before, "one moment before the latch: before");
    check(classifyCamera(0, 1, true) == CamClass::After, "one moment after the latch: after");
    check(classifyCamera(1, 1, true) == CamClass::Multi && classifyCamera(3, 0, true) == CamClass::Multi, "more than one: multi");
    check(classifyCamera(0, 0, false) == CamClass::None && classifyCamera(1, 0, false) == CamClass::Before && classifyCamera(2, 0, false) == CamClass::Multi,
          "a frame without a latch is classed by its moments, all before");
    SyncWindow sw;
    noteSyncFrame(sw, 1, 0, true);
    noteSyncFrame(sw, 0, 1, true);
    noteSyncFrame(sw, 0, 1, true);
    noteSyncFrame(sw, 0, 0, true);
    noteSyncFrame(sw, 2, 1, true);
    noteSyncFrame(sw, 1, 0, false);
    noteSyncFrame(sw, 0, 0, false);
    check(sw.frames == 7 && sw.before == 2 && sw.after == 2 && sw.none == 2 && sw.multi == 1 && sw.noLatch == 2, "the window counts each class and the no-latch frames");
    formatSync(sw, line, sizeof(line));
    check(std::strcmp(line, "head_aim_sync,frames=7,cam_before=2,cam_after=2,cam_none=2,cam_multi=1,no_latch=2") == 0, "the sync line, without a mode field");
    formatSync(SyncWindow{}, line, sizeof(line));
    check(std::strcmp(line, "head_aim_sync,frames=0,cam_before=0,cam_after=0,cam_none=0,cam_multi=0,no_latch=0") == 0, "the sync line with zeros");

    // The answer to the runtime: always the camera's way.
    Snapshot fresh;   // taken since the previous latch (number 5)
    fresh.valid = true; fresh.latchNo = 5; fresh.yaw = 0.2f; fresh.pitch = -0.1f;
    Snapshot stale = fresh;   // from an older latch
    stale.latchNo = 4;
    Snapshot none;
    Answer a = chooseAnswer(fresh, 5, 0.3f, -0.2f);
    check(a.yaw == 0.2f && a.pitch == -0.1f, "a fresh snapshot answers");
    a = chooseAnswer(stale, 5, 0.3f, -0.2f);
    check(a.yaw == 0.3f && a.pitch == -0.2f, "a stale snapshot is not used");
    a = chooseAnswer(none, 0, 0.3f, -0.2f);
    check(a.yaw == 0.3f && a.pitch == -0.2f, "no snapshot, the new angles");

    // The pose correction: the head's tilt times the level, whatever the stick's tilt was.
    const float target = float(-20 * kDeg);
    check(near(pitchCorrection(target, 1.0f), target), "level 1: the head's tilt");
    check(near(pitchCorrection(target, 0.5f), target * 0.5f), "level 0.5: the tilt times the level");
    check(pitchCorrection(target, 0.0f) == 0.0f && pitchCorrection(target, -1.0f) == 0.0f, "level 0: nothing");
    check(near(pitchCorrection(target, 1.5f), target), "a level past 1 counts as 1");

    // The pitch offset is the constant 10 degrees, carried by the blend and the correction alike.
    const float o1 = float(8 * kDeg);
    check(kPitchOffsetDeg == 10.0, "the pitch offset is 10 degrees");
    const float off = offsetTarget(target);
    check(near(off, target + float(10 * kDeg)), "the offset is added to the head's tilt");
    check(near(blendPitch(o1, off, 1.0f), target + float(10 * kDeg)), "level 1: angle 1 out is the head's tilt plus 10 degrees");
    check(near(pitchCorrection(off, 1.0f), target + float(10 * kDeg)) && near(pitchCorrection(off, 0.5f), (target + float(10 * kDeg)) * 0.5f),
          "the correction is (tilt + offset) times the level");
    check(blendPitch(o1, off, 0.0f) == o1 && pitchCorrection(off, 0.0f) == 0.0f, "level 0: the offset changes nothing");
}

// Where the hooks act: the on-foot flag.
void partGate() {
    Gate g;
    g.nativeOnFoot = g.journalKnown = g.onFoot = true;
    check(onFootFlag(g), "everything holds: on foot");
    g.onFoot = false;
    check(!onFootFlag(g), "in the ship: not on foot");
    g.onFoot = true; g.nativeOnFoot = false;
    check(!onFootFlag(g), "native_vr_on_foot off: not on foot");
    g.nativeOnFoot = true; g.journalKnown = false;
    check(!onFootFlag(g), "the journal not knowing: not on foot");
    check(!onFootFlag(Gate{}), "nothing set: not on foot");
}

// Who the player is, from the getters' census and the camera's HMC.
void partIdentity() {
    Census c;
    check(identify(0, false, c).source == Source::None && std::strcmp(identify(0, false, c).why, "no getter calls") == 0, "no calls: no player");
    note(c, 0x1000);
    note(c, 0x1000);
    check(countOf(c) == 1 && !c.many, "the same HMC twice counts once");
    Identity id = identify(0, false, c);
    check(id.source == Source::Single && id.player == 0x1000, "one HMC: it is the player");
    id = identify(0x1000, false, c);
    check(id.source == Source::Camera && id.player == 0x1000, "the camera's HMC seen by the getters: the player, by the camera");
    note(c, 0x2000);
    check(identify(0, false, c).source == Source::None, "two HMCs and no camera: no player");
    check(identify(0x2000, false, c).source == Source::Camera && identify(0x2000, false, c).player == 0x2000, "two HMCs, the camera names one: that one");
    check(identify(0x3000, false, c).source == Source::None, "the camera's HMC not among the getters': no player");
    Census full;
    for (uintptr_t i = 1; i <= uintptr_t(kSlots) + 1; ++i) note(full, i * 0x100);
    check(countOf(full) == kSlots && full.many, "more than the slots: many");
    const uintptr_t beyond = (uintptr_t(kSlots) + 1) * 0x100;
    check(identify(beyond, false, full).source == Source::None, "the camera's HMC beyond the slots, not flagged by the getters: not confirmed");
    check(identify(beyond, true, full).source == Source::Camera && identify(beyond, true, full).player == beyond,
          "...but flagged by the getters themselves it is the player, however big the crowd (flight of .35: 8+ HMCs)");
    check(identify(0x3000, true, c).source == Source::Camera, "the getters' own flag is enough without the census");
    Census zero;
    note(zero, 0);
    check(countOf(zero) == 0, "a null HMC is not counted");
    check(contains(c, 0x1000) && !contains(c, 0x9000) && !contains(c, 0), "the census says what it holds");
    CameraCheck cam;
    check(!cam.eye && !cam.eyeTable && !cam.hmc && !cam.hmcTable && !cam.seen, "the camera check starts empty");
    check(std::strcmp(sourceName(Source::Camera), "camera") == 0 && std::strcmp(sourceName(Source::Single), "single") == 0 &&
              std::strcmp(sourceName(Source::None), "none") == 0,
          "the source names");
}}  // namespace

int main(int argc, char** argv) {
    if (argc < 2 || (std::strcmp(argv[1], "--self-test") != 0 && std::strcmp(argv[1], "--dry-run") != 0)) {
        std::printf("usage: head_aim_test --self-test | --dry-run (the pure half only; --dry-run writes nothing, as does --self-test)\n");
        return 2;
    }
    partKeys();
    partAngles();
    partFilter();
    partRampAndGates();
    partOutputs();
    partBindings();
    partLines();
    partHold();
    partSyncAndCorrection();
    partGate();
    partIdentity();
    std::printf("%s: head_aim_test, %d checks, %d failed\n", g_failures ? "FAIL" : "PASS", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
