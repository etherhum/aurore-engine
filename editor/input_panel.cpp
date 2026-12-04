#include "input_panel.hpp"

#include <imgui.h>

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
    if (!ImGui::Begin("Input")) {
        ImGui::End();
        return;
    }
    const InputPanelModel& model = *view.model;
    const input::ActionState& latest = model.latest();

    if (view.paused) {
        ImGui::TextUnformatted("Paused: no device drives the actions");
    } else if (view.captured) {
        ImGui::TextUnformatted("Mouse captured: keyboard and mouse drive the actions");
        ImGui::TextUnformatted("Escape releases the mouse");
    } else {
        ImGui::TextUnformatted("Click a view to capture the mouse");
    }
    ImGui::Text("Gamepad: %s", view.gamepad_connected ? "connected" : "not connected");
    ImGui::Separator();

    ImGui::Text("move  x %+.2f  y %+.2f   (%s)", static_cast<double>(latest.move.x),
                static_cast<double>(latest.move.y), action_device_text(model.move_device()));
    ImGui::Text("look  x %+8.2f  y %+8.2f   (%s)", static_cast<double>(latest.look.x),
                static_cast<double>(latest.look.y), action_device_text(model.look_device()));
    ImGui::Text("jump  held %s  pressed %u  released %u   (%s)", yes_no(latest.jump.held),
                model.jump_presses(), model.jump_releases(),
                action_device_text(model.jump_device()));
    ImGui::Separator();

    const input::ActionState& tick = view.last_tick;
    ImGui::TextUnformatted("Last tick");
    ImGui::Text("move  x %+.2f  y %+.2f", static_cast<double>(tick.move.x),
                static_cast<double>(tick.move.y));
    ImGui::Text("look  x %+8.2f  y %+8.2f", static_cast<double>(tick.look.x),
                static_cast<double>(tick.look.y));
    ImGui::Text("jump  held %s  pressed %s  released %s", yes_no(tick.jump.held),
                yes_no(tick.jump.pressed), yes_no(tick.jump.released));
    ImGui::End();
}

} // namespace aurore::editor
