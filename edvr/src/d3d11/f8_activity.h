#pragma once
#include <atomic>
#include <cstdint>

namespace edvr {
// Logical activity only, not the shared visibility of menu/toast/FPS.
// Low bit: blocking. Upper bits: revision, including unobserved toggles.
class F8Activity {
 public:
    void update(bool open, float alpha) {
        const uint64_t blocking = open || alpha > 0.0f;
        auto old = read();
        while ((old & 1u) != blocking &&
               !stamp_.compare_exchange_weak(old, ((old >> 1) + 1) * 2 + blocking,
                                            std::memory_order_release, std::memory_order_relaxed)) {}
    }
    uint64_t read() const { return stamp_.load(std::memory_order_acquire); }
 private:
    std::atomic<uint64_t> stamp_{2};
};

inline F8Activity f8Activity;
}
