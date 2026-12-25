#pragma once

#include <aurore/platform/events.hpp>
#include <aurore/platform/input.hpp>
#include <aurore/platform/native_window.hpp>

#include <memory>
#include <string>

namespace aurore::platform {

// The requested client size is in logical units (see WindowGeometry).
struct WindowDesc {
    int width = 1280;
    int height = 720;
    std::string title = "Aurore";
    bool hidden = false;
};

// Platform-agnostic window abstraction. No Win32 (or any future platform
// SDK) type appears in this header — see ADR-0003's principle applied to
// the platform layer as well as the RHI. The thread that creates the window
// pumps it and destroys it (the main thread on a Mac). Native UI events reach
// tool code only through a backend's private hook (win32_ui_hook.hpp on
// Windows, sdl_ui_hook.hpp on a Mac), never through this interface (ADR-0047
// Decision 2).
class Window {
public:
    virtual ~Window() = default;

    // Creates the platform's concrete window implementation (Win32, or SDL3
    // on a Mac). The Mac one is the only window of the process at a time and
    // throws std::runtime_error when it cannot be created. Feeds keyboard, text and mouse events
    // into `input` as they occur, through the shared WindowEventRouter.
    static std::unique_ptr<Window> create(const WindowDesc& desc, InputSystem& input);

    // Processes pending OS messages without blocking. Must be called once
    // per frame before reading input state.
    virtual void pump_events() = 0;

    // True once the user has requested the window be closed (close
    // button, Alt+F4, WM_CLOSE, etc.) or request_close() was called.
    [[nodiscard]] virtual bool should_close() const = 0;

    // Programmatically requests the application loop to stop.
    virtual void request_close() = 0;

    // Takes a request back, before the loop reads should_close() again: the program asks the user
    // first. A minimized window is restored, so that the question can be seen.
    virtual void cancel_close() = 0;

    virtual void set_title(const std::string& title) = 0; // UTF-8

    // The client area's logical and pixel sizes, as of the last pump. Both
    // are empty while the window is minimized.
    [[nodiscard]] virtual WindowGeometry geometry() const = 0;
    // The drawable size in pixels: what a swapchain is created and resized with.
    [[nodiscard]] Extent pixel_size() const {
        return geometry().pixels;
    }

    // The native window lent to a surface (ADR-0047 Decision 2). Valid until
    // this Window is destroyed; destroy every surface made from it first.
    [[nodiscard]] virtual NativeWindow native_window() const = 0;

    // Whether this window has the keyboard focus (spec 0030-input-actions T003).
    [[nodiscard]] virtual bool has_focus() const = 0;

    // Cursor capture (spec 0030-input-actions T003, ADR-0027 section 3): hides the cursor and
    // confines it to the rectangle (client-area pixels, x/y of the top-left corner). Relative
    // motion keeps arriving (InputState::mouse_delta_x/y). The window itself releases the capture
    // when it loses focus, is minimized, moved or resized, closed or destroyed, so the cursor
    // can never stay trapped or hidden; the owner reads cursor_captured() to notice. A zero or
    // negative size is ignored.
    virtual void capture_cursor(int x, int y, int width, int height) = 0;
    // Shows the cursor and frees it; nothing happens when it is not captured.
    virtual void release_cursor() = 0;
    [[nodiscard]] virtual bool cursor_captured() const = 0;
};

} // namespace aurore::platform
