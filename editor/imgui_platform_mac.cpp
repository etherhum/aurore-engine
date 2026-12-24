// The Mac side of the editor's ImGui platform bridge (imgui_platform.hpp): the Mac backend's
// private UI hook feeds ImGui's SDL3 backend.

#include <aurore/platform/sdl_ui_hook.hpp>

#include <SDL3/SDL_events.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <stdexcept>

#include "imgui_platform.hpp"

namespace aurore::editor {

namespace {

// Not a released button: ImGui's backend holds the system's mouse until it sees the release of the
// click that started the capture.
bool is_blocked_input(Uint32 type) noexcept {
    switch (type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_WHEEL:
        return true;
    default:
        return false;
    }
}

} // namespace

ImGuiPlatform::ImGuiPlatform(platform::Window& window, const bool& input_blocked)
    : window_(window) {
    if (!ImGui_ImplSDL3_InitForMetal(platform::sdl::sdl_window(window))) {
        throw std::runtime_error("ImGuiPlatform: the SDL3 backend did not start");
    }
    // The editor has one system window.
    ImGui::GetIO().BackendFlags &= ~ImGuiBackendFlags_PlatformHasViewports;
    platform::sdl::set_ui_event_hook(window, [&input_blocked](const SDL_Event& event) {
        if (!input_blocked || !is_blocked_input(event.type)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
        }
        // Its result says that ImGui read the event, not that the engine must not.
        return false;
    });
}

ImGuiPlatform::~ImGuiPlatform() {
    platform::sdl::set_ui_event_hook(window_, nullptr);
    ImGui_ImplSDL3_Shutdown();
}

void ImGuiPlatform::new_frame() {
    ImGui_ImplSDL3_NewFrame();
}

} // namespace aurore::editor
