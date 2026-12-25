#pragma once

#include <aurore/platform/window.hpp>

namespace aurore::editor {

// The editor's private bridge between the platform window and Dear ImGui's platform backend
// (ADR-0047 Decision 2): the only place the window's native UI events reach ImGui. Windows
// forwards the raw messages through the Win32 backend's private hook to ImGui's Win32
// backend (imgui_platform_win32.cpp). macOS forwards the SDL events to its SDL3 backend
// (imgui_platform_mac.cpp). The engine's own events are unaffected, but on macOS ImGui turns
// text input off when a text field closes, so InputState::text() is then empty.
//
// Create it once the ImGui context exists; destroy it before the context and the window. The
// destructor removes the hook first, so no message reaches ImGui or the editor afterwards.
class ImGuiPlatform {
public:
    // While `input_blocked` reads true, ImGui receives no mouse or keyboard event (the captured
    // mouse in Play, ADR-0027 section 6); the engine still receives them. The flag must outlive
    // this bridge.
    ImGuiPlatform(platform::Window& window, const bool& input_blocked);
    ~ImGuiPlatform();

    ImGuiPlatform(const ImGuiPlatform&) = delete;
    ImGuiPlatform& operator=(const ImGuiPlatform&) = delete;

    // Starts ImGui's platform frame (display size, time, mouse cursor), before ImGui::NewFrame().
    // ImGui works in window units on every host; DisplayFramebufferScale leads to pixels.
    void new_frame();

private:
    platform::Window& window_;
    // Windows only: ImGui's backend follows the pointer over the client area (1) or the frame (2).
    [[maybe_unused]] int pointer_area_ = 0;
};

} // namespace aurore::editor
