#pragma once

#include <optional>

#include "menu_bar.hpp"

namespace aurore::editor {

// The command of the chord that the keyboard pressed this frame (keymap.hpp). None while text is
// typed, a widget or the gizmo is dragged, or a menu is open. Call it after the panels, so that it
// sees what they did with this frame's keys.
[[nodiscard]] std::optional<MenuCommand> pressed_command(bool playing);

} // namespace aurore::editor
