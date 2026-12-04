#pragma once

#include <aurore/input/actions.hpp>

#include "play_input.hpp"

namespace aurore::editor {

// The Input panel (spec 0030-input-actions T003, ADR-0027 section 7): a debug view shown while
// Play runs, with the live `move`, `look` and `jump` values, the device that last drove each
// action, the last tick's snapshot, the gamepad connection and the capture state. Drawing only:
// every value comes from the ImGui-free model (play_input.hpp) and the Play session.
struct InputPanelView {
    const InputPanelModel* model = nullptr;
    input::ActionState last_tick;
    bool captured = false;
    bool paused = false;
    bool gamepad_connected = false;
};

void draw_input_panel(const InputPanelView& view);

} // namespace aurore::editor
