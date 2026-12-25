// The Win32 side of the editor's ImGui platform bridge (imgui_platform.hpp): the Windows
// backend's private UI hook feeds ImGui's Win32 backend.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <aurore/platform/win32_ui_hook.hpp>

#include <imgui.h>
#include <imgui_impl_win32.h>
#include <stdexcept>
#include <windowsx.h>

#include "imgui_platform.hpp"

// Per imgui_impl_win32.h's own instructions, the handler is not declared in that header (so it
// does not drag <windows.h> into every consumer); this file declares it.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam,
                                                             LPARAM lParam);

namespace aurore::editor {

namespace {

// ImGui's backend gives it pixels. On a scaled display the bridge adds the same position in window
// units right after: ImGui reads both together and keeps the last one.
void add_pointer(POINT pixels, ImVec2 scale) {
    ImGui::GetIO().AddMousePosEvent(static_cast<float>(pixels.x) / scale.x,
                                    static_cast<float>(pixels.y) / scale.y);
}

bool scaled(const platform::WindowGeometry& geometry) {
    return !geometry.logical.empty() && geometry.logical != geometry.pixels;
}

// By axis: the units are whole, so the two differ a little at 125 or 150%.
ImVec2 scale_of(const platform::WindowGeometry& geometry) {
    return {static_cast<float>(geometry.pixels.width) / static_cast<float>(geometry.logical.width),
            static_cast<float>(geometry.pixels.height) /
                static_cast<float>(geometry.logical.height)};
}

} // namespace

ImGuiPlatform::ImGuiPlatform(platform::Window& window, const bool& input_blocked)
    : window_(window) {
    const platform::NativeWindow native = window.native_window();
    if (native.kind != platform::NativeWindowKind::Win32) {
        throw std::invalid_argument("ImGuiPlatform: not a Win32 window");
    }
    platform::win32::set_ui_message_hook(
        window, [this, &input_blocked](const platform::win32::Message& message) -> bool {
            const UINT msg = message.msg;
            const bool input_message = (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) ||
                                       (msg >= WM_KEYFIRST && msg <= WM_KEYLAST);
            if (input_blocked && input_message) {
                return false;
            }
            const auto hwnd = static_cast<HWND>(message.hwnd);
            const auto lparam = static_cast<LPARAM>(message.lparam);
            const LRESULT result = ImGui_ImplWin32_WndProcHandler(
                hwnd, msg, static_cast<WPARAM>(message.wparam), lparam);
            if (msg == WM_MOUSEMOVE || msg == WM_NCMOUSEMOVE) {
                pointer_area_ = msg == WM_MOUSEMOVE ? 1 : 2;
                if (const platform::WindowGeometry geometry = window_.geometry();
                    scaled(geometry)) {
                    POINT position{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
                    if (msg == WM_NCMOUSEMOVE) {
                        ScreenToClient(hwnd, &position);
                    }
                    add_pointer(position, scale_of(geometry));
                }
            } else if ((msg == WM_MOUSELEAVE && pointer_area_ == 1) ||
                       (msg == WM_NCMOUSELEAVE && pointer_area_ == 2)) {
                pointer_area_ = 0;
            }
            return result != 0;
        });
    ImGui_ImplWin32_Init(native.window);
    // The editor has one system window.
    ImGui::GetIO().BackendFlags &= ~ImGuiBackendFlags_PlatformHasViewports;

    // ImGui places the window of an input method in pixels. Its function is the same in every
    // context.
    ImGuiPlatformIO& system = ImGui::GetPlatformIO();
    static const auto kPlace = system.Platform_SetImeDataFn;
    system.Platform_SetImeDataFn = [](ImGuiContext* context, ImGuiViewport* viewport,
                                      ImGuiPlatformImeData* data) {
        const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
        ImGuiPlatformImeData pixels = *data;
        pixels.InputPos.x *= scale.x; // the viewport of the one window starts at 0
        pixels.InputPos.y *= scale.y;
        pixels.InputLineHeight *= scale.y;
        kPlace(context, viewport, &pixels);
    };
}

ImGuiPlatform::~ImGuiPlatform() {
    platform::win32::set_ui_message_hook(window_, nullptr);
    ImGui_ImplWin32_Shutdown();
}

void ImGuiPlatform::new_frame() {
    ImGui_ImplWin32_NewFrame();
    const platform::WindowGeometry geometry = window_.geometry();
    ImGuiIO& io = ImGui::GetIO();
    if (!scaled(geometry)) {
        io.DisplayFramebufferScale = {1.0F, 1.0F};
        return;
    }
    const ImVec2 scale = scale_of(geometry);
    io.DisplayFramebufferScale = scale;
    io.DisplaySize = {static_cast<float>(geometry.logical.width),
                      static_cast<float>(geometry.logical.height)};
    // The backend asks the system where the pointer is while no message follows it.
    const auto hwnd = static_cast<HWND>(window_.native_window().window);
    POINT position{};
    if (pointer_area_ == 0 && GetForegroundWindow() == hwnd && GetCursorPos(&position) != FALSE &&
        ScreenToClient(hwnd, &position) != FALSE) {
        add_pointer(position, scale);
    }
}

} // namespace aurore::editor
