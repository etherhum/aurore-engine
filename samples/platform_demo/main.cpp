// Milestone M1 vertical-slice sample: opens a resizable window, pumps
// input, and echoes key/mouse state changes to the log. Demonstrates the
// platform layer (Window, InputSystem, Application, logging) end to end.
// See .specify/specs/0001-platform-layer/spec.md acceptance criteria.

#include <aurore/core/logging.hpp>
#include <aurore/platform/application.hpp>

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::MouseButton;
using aurore::platform::WindowDesc;

namespace {

void log_input_transitions(const aurore::platform::InputState& input) {
    constexpr Key keys_to_watch[] = {Key::W,      Key::A,  Key::S,    Key::D,    Key::Space,
                                     Key::Escape, Key::Up, Key::Down, Key::Left, Key::Right};

    for (Key key : keys_to_watch) {
        if (input.was_pressed(key)) {
            AURORE_LOG_INFO("Sample", "Key pressed: {}", static_cast<int>(key));
        }
        if (input.was_released(key)) {
            AURORE_LOG_INFO("Sample", "Key released: {}", static_cast<int>(key));
        }
    }
}

} // namespace

int main() {
    aurore::core::Log::init();
    AURORE_LOG_INFO("Sample", "Starting Aurore platform_demo sample.");

    WindowDesc desc;
    desc.width = 1280;
    desc.height = 720;
    desc.title = "Aurore - Platform Demo (M1)";

    Application app(desc);

    app.run([&app](float delta_seconds) {
        const auto& input = app.input().state();

        log_input_transitions(input);

        if (input.was_pressed(Key::Escape)) {
            AURORE_LOG_INFO("Sample", "Escape pressed, closing.");
            app.window().request_close();
        }

        (void)delta_seconds;
    });

    AURORE_LOG_INFO("Sample", "Window closed, exiting cleanly.");
    return 0;
}
