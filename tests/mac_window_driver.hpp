#pragma once

// What a user does to a window, done to a real one by the hidden [gui] cases. Main thread only.
// `window` is the NSWindow of platform::Window::native_window().

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace aurore::test {

void set_window_size(void* window, int width, int height);
void minimize_window(void* window);
void restore_window(void* window);
// The number of views with a Metal layer in the window.
[[nodiscard]] std::size_t metal_views(void* window);
// The width and height of the last such layer's drawables, in pixels.
[[nodiscard]] std::array<int, 2> drawable_size(void* window);
// The sRGB pixel the display shows in the middle of the window's content, or nullopt when macOS
// gives no picture. A process may capture its own windows without a permission.
[[nodiscard]] std::optional<std::array<std::uint8_t, 3>> shown_color(void* window);

} // namespace aurore::test
