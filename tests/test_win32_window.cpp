// The Win32 window with real messages (0051:T012): Alt+F4 closes it.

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
