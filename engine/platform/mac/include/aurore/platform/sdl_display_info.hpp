#pragma once

// Where a Mac window is and what its display does to it: a diagnostic for the platform sample
// (0047:T017). Private to the Mac backend, like sdl_ui_hook.hpp; the engine's own geometry is
// Window::geometry(). Only targets that link the Mac backend (aurore_platform) can include it.

#include <aurore/platform/window.hpp>

#include <string>

namespace aurore::platform::sdl {

// Positions and sizes are in window coordinates (logical units, y down, the main display at 0, 0).
struct DisplayInfo {
    // Top-left corner of the window's client area.
    int window_x = 0;
    int window_y = 0;
    // The display that holds most of the window; empty when the system names none.
    std::string display;
    int display_x = 0;
    int display_y = 0;
    Extent display_size;
    // Drawable pixels per logical unit.
    float pixel_density = 0.0F;
    // The size the user expects content to have, in pixels per unit of a display at 100%.
    float content_scale = 0.0F;

    friend bool operator==(const DisplayInfo&, const DisplayInfo&) = default;
};

// Asks the system each time, so it follows a move, another display or a changed resolution. Main
// thread only. Throws std::invalid_argument for a window from another backend.
[[nodiscard]] DisplayInfo display_info(const Window& window);

} // namespace aurore::platform::sdl
