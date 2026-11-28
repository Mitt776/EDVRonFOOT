#pragma once
#include "native_menu.h"
#include "f8_signal.h"

// Private shim/graphics extension of the existing acquire negotiation.
// v1 retains its original layout and callbacks.
constexpr uint32_t EDVR_NATIVE_MENU_VERSION_2 = 2u;
using EdvrNativeMenuTreatEyeTagged = HRESULT(WINAPI *)(void*, uint32_t,
    ID3D11Texture2D*, const float*, ID3D11Texture2D**, float*, bool*);
// Called on the XR owner, not the producer. No locks, waits or GPU calls.
// A null session expires the thread-local snapshot; otherwise this scopes it
// to the imminent, synchronous real xrEndFrame.
using EdvrNativeMenuFrameAck = void(WINAPI *)(void*, XrSession, XrTime, bool);
struct EdvrNativeMenuTableV2 {
    EdvrNativeMenuTable base;
    EdvrNativeMenuTreatEyeTagged treatEyeTagged;
    EdvrNativeMenuFrameAck frameAck;
};
