#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>

namespace aurore::editor {

// One sample per non-minimized frame. Play consumes the delta, and its display
// time (including interpolation and manual steps) takes over until Stop.
class SceneClock {
public:
    using Steady = std::chrono::steady_clock;
    using Now = std::function<Steady::time_point()>;

    explicit SceneClock(std::optional<double> fixed_step = {}, Now now = Steady::now);
    [[nodiscard]] double begin_frame(float wall_delta);
    void begin_play() noexcept {
        play_origin_ = elapsed_;
    }
    [[nodiscard]] double seconds(std::optional<double> play_seconds = {}) const noexcept {
        return play_seconds ? play_origin_ + *play_seconds : elapsed_;
    }

private:
    std::optional<double> step_;
    Now now_;
    Steady::time_point start_{};
    std::uint64_t frame_ = 0;
    double elapsed_ = 0.0;
    double play_origin_ = 0.0;
};

} // namespace aurore::editor
