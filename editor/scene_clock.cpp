#include "scene_clock.hpp"

#include <aurore/simulation/tick_clock.hpp>

#include <cmath>
#include <stdexcept>
#include <utility>

#include "frame_options.hpp"

namespace aurore::editor {

static_assert(kMaxFixedStep == simulation::TickClock::kMaxFrameSeconds);

SceneClock::SceneClock(std::optional<double> fixed_step, Now now)
    : step_(fixed_step), now_(std::move(now)) {
    if (!step_) {
        start_ = now_();
    } else if (!std::isfinite(*step_) || *step_ < 0.0 || *step_ > kMaxFixedStep) {
        throw std::invalid_argument("Invalid fixed scene step");
    }
}

double SceneClock::begin_frame(float wall_delta) {
    if (step_) {
        // Frame zero starts at t=0. Multiplication avoids accumulated drift.
        elapsed_ = static_cast<double>(frame_++) * *step_;
        return *step_;
    }
    elapsed_ = std::chrono::duration<double>(now_() - start_).count();
    return wall_delta;
}

} // namespace aurore::editor
