// The Win32 window with real messages (0051:T012): Alt+F4 closes it, and the scale of
// its display gives its two sizes.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <aurore/platform/input.hpp>
#include <aurore/platform/native_window.hpp>
#include <aurore/platform/window.hpp>

#include <catch2/catch_test_macros.hpp>
#include <memory>

using namespace aurore::platform;

namespace {

constexpr LPARAM kAltHeld = LPARAM{KF_ALTDOWN} << 16;
constexpr LPARAM kRepeated = LPARAM{KF_REPEAT} << 16;

// What Windows posts for a key pressed while Alt is held.
void press(Window& window, WPARAM key, LPARAM flags) {
    REQUIRE(PostMessageW(static_cast<HWND>(window.native_window().window), WM_SYSKEYDOWN, key,
                         flags | 1) != FALSE);
    window.pump_events();
}

} // namespace

TEST_CASE("Alt+F4 asks a Win32 window to close, other keys with Alt do not", "[platform][window]") {
    InputSystem input;
    const std::unique_ptr<Window> window =
        Window::create({.width = 320, .height = 240, .hidden = true}, input);
    REQUIRE(window->native_window().window != nullptr);

    press(*window, 'W', kAltHeld);
    CHECK(input.state().is_down(Key::W)); // the engine still gets the key
    // F4 without Alt, for a window without the keyboard.
    press(*window, VK_F4, 0);
    CHECK_FALSE(window->should_close());

    press(*window, VK_F4, kAltHeld);
    CHECK(window->should_close());

    // The question about unsaved work was cancelled while the keys were still held.
    window->cancel_close();
    press(*window, VK_F4, kAltHeld | kRepeated);
    CHECK_FALSE(window->should_close());
    press(*window, VK_F4, kAltHeld);
    CHECK(window->should_close());
}

TEST_CASE("A Win32 window follows the scale of its display", "[platform][window]") {
    InputSystem input;
    const std::unique_ptr<Window> window =
        Window::create({.width = 640, .height = 480, .hidden = true}, input);
    auto* const hwnd = static_cast<HWND>(window->native_window().window);
    REQUIRE(hwnd != nullptr);
    // The tests are not DPI aware: one pixel per unit on every display.
    CHECK(window->geometry().logical == window->geometry().pixels);

    // As when the window goes to a display at 150%: the system suggests the new rectangle.
    RECT outer{};
    REQUIRE(GetWindowRect(hwnd, &outer) != FALSE);
    RECT suggested{outer.left, outer.top, outer.left + 960, outer.top + 720};
    SendMessageW(hwnd, WM_DPICHANGED, MAKEWPARAM(144, 144), reinterpret_cast<LPARAM>(&suggested));
    REQUIRE(GetWindowRect(hwnd, &outer) != FALSE);
    CHECK(outer.right - outer.left == 960);
    CHECK(outer.bottom - outer.top == 720);
    RECT client{};
    REQUIRE(GetClientRect(hwnd, &client) != FALSE);
    CHECK(window->geometry().pixels == Extent{.width = client.right, .height = client.bottom});
    CHECK(window->geometry().logical ==
          Extent{.width = MulDiv(client.right, 2, 3), .height = MulDiv(client.bottom, 2, 3)});

    // The scale alone changes, at the same number of pixels.
    SendMessageW(hwnd, WM_DPICHANGED, MAKEWPARAM(192, 192), reinterpret_cast<LPARAM>(&suggested));
    CHECK(window->geometry().pixels == Extent{.width = client.right, .height = client.bottom});
    CHECK(window->geometry().logical ==
          Extent{.width = MulDiv(client.right, 1, 2), .height = MulDiv(client.bottom, 1, 2)});
}
