#pragma once

#include <aurore/platform/input.hpp>

#include <cstdint>
#include <functional>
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

    // Raw OS message hook (spec 0012-editor-shell T002): invoked at the
    // very top of the window's message procedure, before any engine-
    // internal handling, with the native window handle and the raw
    // message parameters (kept as void*/generic-width integers, not
    // Win32 types, so this header stays platform-agnostic in its type
    // signatures even though the semantics are inherently Win32-shaped
    // today). Returning true means the hook fully handled the message -
    // the window's own processing for that message is skipped this call.
    // Exists specifically so tool code (the editor) can forward messages
    // to a third-party UI backend (Dear ImGui's Win32 backend) without
    // that backend becoming a platform-layer dependency - mirrors
    // engine/rhi/vulkan_native_handles.hpp's identical "narrow escape
    // hatch for tool code" reasoning. Not used by any sample/engine
    // code; a no-op hook is the default.
    using RawMessageHook = std::function<bool(void* hwnd, std::uint32_t msg, std::uintptr_t wparam,
                                              std::intptr_t lparam)>;
    virtual void set_message_hook(RawMessageHook hook) = 0;
};

} // namespace aurore::platform
