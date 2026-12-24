#pragma once

// What the pointer and the keys do this frame, and to the last widget.

#include "layout.hpp"

namespace aurore::editor::kit {

// The last widget took the pointer or the keyboard this frame: its edit begins.
[[nodiscard]] bool item_activated();
// It let go this frame, or the same frame for a click: its edit ends.
[[nodiscard]] bool item_deactivated();
[[nodiscard]] bool item_active();
// The left button went down on it this frame.
[[nodiscard]] bool item_clicked();
// Under the pointer, with nothing else in front. While something is dragged only `during_drag`
// tells.
[[nodiscard]] bool item_hovered(bool during_drag = false);
[[nodiscard]] bool item_visible();
[[nodiscard]] Rect item_rect();
[[nodiscard]] bool any_item_active();

[[nodiscard]] bool window_hovered(bool during_drag = false);

struct Mouse {
    Vec2 position;
    Vec2 pressed_at;           // where the left button last went down
    bool left_pressed = false; // this frame
    bool left_down = false;
    bool right_down = false;
    bool middle_down = false;
    bool wheel = false; // turned this frame
};
[[nodiscard]] Mouse mouse();

struct Modifiers {
    bool command = false; // Ctrl, and Cmd on a Mac
    bool shift = false;
    bool alt = false;
};
[[nodiscard]] Modifiers modifiers();
// A key of the letters A to Z, given as an uppercase character, went down this frame.
[[nodiscard]] bool letter_pressed(char letter);
// A text field has the keyboard.
[[nodiscard]] bool wants_text();

} // namespace aurore::editor::kit
