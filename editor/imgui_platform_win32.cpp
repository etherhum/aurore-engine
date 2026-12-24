// The Win32 side of the editor's ImGui platform bridge (imgui_platform.hpp): the Windows
// backend's private UI hook feeds ImGui's Win32 backend.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <aurore/platform/win32_ui_hook.hpp>

#include <imgui.h>
#include <imgui_impl_win32.h>
#include <stdexcept>

#include "imgui_platform.hpp"

// Per imgui_impl_win32.h's own instructions, the handler is not declared in that header (so it
// does not drag <windows.h> into every consumer); this file declares it.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam,
                                                             LPARAM lParam);

namespace aurore::editor {

ImGuiPlatform::ImGuiPlatform(platform::Window& window, const bool& input_blocked)
    : window_(window) {
    const platform::NativeWindow native = window.native_window();
    if (native.kind != platform::NativeWindowKind::Win32) {
        throw std::invalid_argument("ImGuiPlatform: not a Win32 window");
    }
    platform::win32::set_ui_message_hook(
        window, [&input_blocked](const platform::win32::Message& message) -> bool {
            const UINT msg = message.msg;
            const bool input_message = (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) ||
                                       (msg >= WM_KEYFIRST && msg <= WM_KEYLAST);
            if (input_blocked && input_message) {
                return false;
            }
            const LRESULT result = ImGui_ImplWin32_WndProcHandler(
                static_cast<HWND>(message.hwnd), msg, static_cast<WPARAM>(message.wparam),
                static_cast<LPARAM>(message.lparam));
            return result != 0;
        });
    ImGui_ImplWin32_Init(native.window);
    // The editor has one system window.
    ImGui::GetIO().BackendFlags &= ~ImGuiBackendFlags_PlatformHasViewports;
}

ImGuiPlatform::~ImGuiPlatform() {
    platform::win32::set_ui_message_hook(window_, nullptr);
    ImGui_ImplWin32_Shutdown();
}

void ImGuiPlatform::new_frame() {
    ImGui_ImplWin32_NewFrame();
}

} // namespace aurore::editor
