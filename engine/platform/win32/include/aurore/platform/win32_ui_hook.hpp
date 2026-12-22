#pragma once

// The Windows backend's private UI hook (ADR-0047 Decision 2). Tool code that drives a
// third-party UI backend (the editor's Dear ImGui Win32 adapter) receives the raw window
// messages here; nothing in the portable platform contract exposes them. Only targets that
// link the Windows backend (aurore_platform) can include this header. It mirrors
// rhi/vulkan_native_handles.hpp: a narrow escape hatch for tool code.

#include <aurore/platform/window.hpp>

#include <cstdint>
#include <functional>

namespace aurore::platform::win32 {

// One message as the window procedure receives it: HWND, UINT, WPARAM and LPARAM, kept as
// opaque or integer types so this header does not include <windows.h>.
struct Message {
    void* hwnd = nullptr;
    std::uint32_t msg = 0;
    std::uintptr_t wparam = 0;
    std::intptr_t lparam = 0;
};

// Runs first in the window procedure for every message. Returning true means the hook handled
// the message fully and the window's own processing (the engine's events) is skipped.
using UiMessageHook = std::function<bool(const Message& message)>;

// Installs the hook of a window that Window::create made on Windows, replacing any previous
// one; an empty hook removes it. Remove it before whatever it calls into is destroyed.
// Throws std::invalid_argument for a window from another backend.
void set_ui_message_hook(Window& window, UiMessageHook hook);

} // namespace aurore::platform::win32
