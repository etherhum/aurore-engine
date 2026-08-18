#pragma once

#include <aurore/platform/input.hpp>

#include <memory>
#include <string>

namespace aurore::platform {

struct WindowDesc {
    int width = 1280;
    int height = 720;
    std::string title = "Aurore";
};

// Platform-agnostic window abstraction. No Win32 (or any future platform
// SDK) type appears in this header — see ADR-0003's principle applied to
// the platform layer as well as the RHI.
class Window {
public:
    virtual ~Window() = default;

    // Creates the platform's concrete window implementation (currently
    // Win32 only). Feeds keyboard/mouse events into `input` as they occur.
    static std::unique_ptr<Window> create(const WindowDesc& desc, InputSystem& input);

    // Processes pending OS messages without blocking. Must be called once
    // per frame before reading input state.
    virtual void pump_events() = 0;

    // True once the user has requested the window be closed (close
    // button, Alt+F4, WM_CLOSE, etc.) or request_close() was called.
    [[nodiscard]] virtual bool should_close() const = 0;

    // Programmatically requests the application loop to stop.
    virtual void request_close() = 0;

    [[nodiscard]] virtual int width() const = 0;
    [[nodiscard]] virtual int height() const = 0;

    // Opaque native handle (HWND on Windows) for backends (e.g. the
    // future Vulkan swapchain) that need it. Callers must not assume a
    // specific type outside platform-specific backend code.
    [[nodiscard]] virtual void* native_handle() const = 0;
};

} // namespace aurore::platform
