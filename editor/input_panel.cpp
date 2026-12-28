#include "input_panel.hpp"

#include <format>

#include "kit/widgets.hpp"

namespace aurore::editor {

namespace {

const char* yes_no(bool value) noexcept {
    return value ? "yes" : "no";
}

} // namespace

void draw_input_panel(const InputPanelView& view) {
    if (view.model == nullptr) {
        return;
    }
    const kit::Scope window = kit::window("Input");
    if (!window) {
        return;
    }
    const InputPanelModel& model = *view.model;
    const input::ActionState& latest = model.latest();

    if (view.paused) {
        kit::text("Paused: no device drives the actions");
    } else if (view.captured) {
        kit::text("Mouse captured: keyboard and mouse drive the actions");
        kit::text("Escape releases the mouse");
    } else {
        kit::text("Click the view to capture the mouse");
    }
    kit::text(std::format("Gamepad: {}", view.gamepad_connected ? "connected" : "not connected"));
    kit::separator();

    kit::text(std::format("move  x {:+.2f}  y {:+.2f}   ({})", latest.move.x, latest.move.y,
                          action_device_text(model.move_device())));
    kit::text(std::format("look  x {:+8.2f}  y {:+8.2f}   ({})", latest.look.x, latest.look.y,
                          action_device_text(model.look_device())));
    kit::text(std::format("jump  held {}  pressed {}  released {}   ({})", yes_no(latest.jump.held),
                          model.jump_presses(), model.jump_releases(),
                          action_device_text(model.jump_device())));
    kit::text(std::format("run   held {}   ({})", yes_no(latest.run),
                          action_device_text(model.run_device())));
    kit::separator();

    const input::ActionState& tick = view.last_tick;
    kit::text("Last tick");
    kit::text(std::format("move  x {:+.2f}  y {:+.2f}", tick.move.x, tick.move.y));
    kit::text(std::format("look  x {:+8.2f}  y {:+8.2f}", tick.look.x, tick.look.y));
    kit::text(std::format("jump  held {}  pressed {}  released {}", yes_no(tick.jump.held),
                          yes_no(tick.jump.pressed), yes_no(tick.jump.released)));
    kit::text(std::format("run   held {}", yes_no(tick.run)));
}

} // namespace aurore::editor
