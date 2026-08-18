#pragma once

#include <chrono>

namespace aurore::platform {

// Measures per-frame delta time using a steady clock. Not a fixed-update
// accumulator — that is explicitly out of scope for M1 (spec
// 0001-platform-layer, non-goals); this only measures wall-clock frame
// time for the application loop and for simple profiling.
class FrameClock {
public:
    FrameClock() : last_(Clock::now()) {}

    // Returns the seconds elapsed since the previous call to tick() (or
    // construction, for the first call), and resets the internal marker.
    [[nodiscard]] float tick() noexcept {
        const auto now = Clock::now();
        const std::chrono::duration<float> delta = now - last_;
        last_ = now;
        return delta.count();
    }

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point last_;
};

} // namespace aurore::platform
