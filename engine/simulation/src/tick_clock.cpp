#include "aurore/simulation/tick_clock.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace aurore::simulation {

int TickClock::consume_due_ticks(float frame_delta_seconds) {
    if (!std::isfinite(frame_delta_seconds) || frame_delta_seconds < 0.0F) {
        throw std::invalid_argument("Simulation frame delta must be finite and nonnegative");
    }
    // The same arithmetic as JoltPhysicsBackend::step (ADR-0013), so tick counts match it.
    accumulated_seconds_ += std::min(static_cast<double>(frame_delta_seconds), kMaxFrameSeconds);
    // Only absorbs double roundoff at the exact tick boundary.
    constexpr double boundary_tolerance =
        physics::kFixedTickSeconds * 8.0 * std::numeric_limits<double>::epsilon();
    int due = 0;
    while (due < kMaxTicksPerFrame &&
           accumulated_seconds_ + boundary_tolerance >= physics::kFixedTickSeconds) {
        accumulated_seconds_ = std::max(0.0, accumulated_seconds_ - physics::kFixedTickSeconds);
        ++due;
    }
    return due;
}

float TickClock::remainder_fraction() const noexcept {
    return static_cast<float>(
        std::clamp(accumulated_seconds_ / physics::kFixedTickSeconds, 0.0, 1.0));
}

void TickClock::reset() noexcept {
    accumulated_seconds_ = 0.0;
    total_ticks_ = 0;
    actions_.clear();
}

} // namespace aurore::simulation
