#pragma once

// What the pointer and the keys do this frame, and to the last widget.

#include <cstdint>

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
// Names the widget with this label among all of them, where it is drawn: not 0.
[[nodiscard]] std::uint32_t item_name(const char* label);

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
    bool other = false; // Ctrl on a Mac, the Windows key elsewhere

    friend bool operator==(const Modifiers&, const Modifiers&) = default;
};
[[nodiscard]] Modifiers modifiers();

// The keys of the editor's shortcuts. A letter is the one that the keyboard's layout types.
// clang-format off
enum class Key : std::uint8_t {
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Enter, Escape, Backspace, Delete, F2, F4, Up, Down,
};
// clang-format on
// It went down this frame. A key that is held counts once, or with `repeat` again and again.
[[nodiscard]] bool key_pressed(Key key, bool repeat = false);
// A text field has the keyboard.
[[nodiscard]] bool wants_text();

} // namespace aurore::editor::kit
