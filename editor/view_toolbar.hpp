#pragma once

#include <optional>

#include "kit/layout.hpp"
#include "menu_bar.hpp"
#include "user_settings.hpp"

namespace aurore::editor {

// The window of the 3D view, which is also its name in the dock layout.
inline constexpr const char* kViewWindow = "Viewport";
// Without a layout, as in a scenario: the first frame already has room for the image. Whoever opens
// the window first in a frame gives it.
inline constexpr kit::Vec2 kViewWindowSize{.x = 1024.0F, .y = 768.0F};

// The controls above the view (0051:T004 and T006): lit or unlit, the tools, their axes and steps,
// and Play, Pause, Step and Stop, by icon alone where the window is narrow. Returns the command of
// the button clicked this frame, to run after the panels like a menu item. The list beside Snap
// changes `steps`. Call before ViewportPanel::draw_panel, which adds the image to the same window.
[[nodiscard]] std::optional<MenuCommand> draw_view_toolbar(const MenuState& state,
                                                           SnapSteps& steps);

} // namespace aurore::editor
