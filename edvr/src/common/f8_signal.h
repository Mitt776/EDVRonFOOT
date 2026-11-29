#pragma once

#include <stdint.h>
#include <openxr/openxr.h>

// Public C ABI for the EDVRonFOOT graphics DLL (Windows x64).
#define EDVR_F8_QUERY_EXPORT "edvrQueryF8Frame"
#define EDVR_F8_FRAME_V1 1u
#define EDVR_F8_UNKNOWN 0u
#define EDVR_F8_CLOSED 1u
#define EDVR_F8_BLOCKING 2u

typedef struct EdvrF8Frame {
    uint32_t size;
    uint32_t version;
    XrSession session;
    XrTime displayTime;
    uint64_t generation;
    uint64_t revision;
    uint32_t state;
    uint32_t reserved;
} EdvrF8Frame;

// Caller initializes size/version. A nonzero return supplies one coherent
// snapshot; zero means unavailable/incompatible. Never wait on menu or GPU.
typedef uint32_t (XRAPI_PTR *PFN_edvrQueryF8Frame)(XrSession, XrTime, EdvrF8Frame*);
