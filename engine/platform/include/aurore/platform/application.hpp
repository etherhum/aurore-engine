#pragma once

#include <aurore/platform/input.hpp>
#include <aurore/platform/time.hpp>
#include <aurore/platform/window.hpp>

#include <functional>
#include <memory>

namespace aurore::platform {

// Minimal application/engine loop skeleton (spec 0001-platform-layer, R7).
// Pumps the window, refreshes input state, and calls a per-frame callback
// with the measured delta time. No fixed-update/accumulator pattern and no
// scene/ECS integration — those come with later milestones.
class Application {
public:
    explicit Application(const WindowDesc& desc) : window_(Window::create(desc, input_)) {}

    [[nodiscard]] Window& window() noexcept {
        return *window_;
    }
    [[nodiscard]] InputSystem& input() noexcept {
        return input_;
    }

    // Runs the loop until the window requests close. `on_update` receives
    // the delta time (seconds) since the previous frame.
    void run(const std::function<void(float delta_seconds)>& on_update) {
        while (!window_->should_close()) {
            input_.begin_frame();
            window_->pump_events();

            const float dt = clock_.tick();
            if (on_update) {
                on_update(dt);
            }
        }
    }

private:
    InputSystem input_;
    std::unique_ptr<Window> window_;
    FrameClock clock_;
};

} // namespace aurore::platform
