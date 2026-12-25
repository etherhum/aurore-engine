#pragma once

#include <optional>

#include "menu_bar.hpp"

namespace aurore::editor {

// The command of the chord that the keyboard pressed this frame (keymap.hpp). None while text is
// typed, a widget or the gizmo is dragged, a menu is open, or the right button is held: W, A, S and
// D then fly the camera (view_camera.hpp). Call it after the panels, so that it
// sees what they did with this frame's keys.
[[nodiscard]] std::optional<MenuCommand> pressed_command(bool playing);

} // namespace aurore::editor
