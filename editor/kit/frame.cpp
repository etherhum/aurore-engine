#include "frame.hpp"

// clang-format off
#include <imgui.h>
#include <ImGuizmo.h>
// clang-format on
#include <imgui_internal.h> // DockBuilder: how ImGui documents a default arrangement

#include "backend.hpp"
#include "fonts.hpp"
#include "style.hpp"

namespace aurore::editor::kit {

namespace {

ImGuiDir direction(Side side) {
    switch (side) {
    case Side::Left:
        return ImGuiDir_Left;
    case Side::Right:
        return ImGuiDir_Right;
    case Side::Up:
        return ImGuiDir_Up;
    case Side::Down:
        break;
    }
    return ImGuiDir_Down;
}

} // namespace

void create_context(const char* layout_file, const std::filesystem::path& fonts) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = layout_file;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    // Drags inside a window edit the scene; title bars and tabs still move windows.
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    apply_style();
    static_cast<void>(load_fonts(fonts)); // logs a missing file
}

void destroy_context() {
    ImGui::DestroyContext();
}

void begin_frame() {
    ImGui::NewFrame();
    close_popup_on_escape();
    ImGuizmo::BeginFrame();
}

void end_frame() {
    ImGui::Render();
}

void block_input(bool blocked) {
    constexpr ImGuiConfigFlags kBlocked = ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoKeyboard |
                                          ImGuiConfigFlags_NoMouseCursorChange;
    ImGuiIO& io = ImGui::GetIO();
    for (int button = 0; button < ImGuiMouseButton_COUNT; ++button) {
        io.AddMouseButtonEvent(button, false);
    }
    if (blocked) {
        io.ConfigFlags |= kBlocked;
    } else {
        io.ConfigFlags &= ~kBlocked;
    }
}

Scope status_bar() {
    constexpr ImGuiWindowFlags kFlags =
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar;
    // The menu bar of a window: one row, centred, that lays its content out side by side.
    const bool shown = ImGui::BeginViewportSideBar("##StatusBar", ImGui::GetMainViewport(),
                                                   ImGuiDir_Down, ImGui::GetFrameHeight(), kFlags);
    if (shown && ImGui::BeginMenuBar()) {
        return {true, [] {
                    ImGui::EndMenuBar();
                    ImGui::End();
                }};
    }
    return {false, &ImGui::End};
}

DockNode dock_space() {
    return ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode);
}

bool begin_arrangement(DockNode space) {
    const ImGuiViewport* const viewport = ImGui::GetMainViewport();
    if (space == 0 || viewport == nullptr || !(viewport->WorkSize.x >= 1.0F) ||
        !(viewport->WorkSize.y >= 1.0F)) {
        return false;
    }
    ImGui::DockBuilderRemoveNode(space);
    ImGui::DockBuilderAddNode(space, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodePos(space, viewport->WorkPos);
    ImGui::DockBuilderSetNodeSize(space, viewport->WorkSize);
    return true;
}

DockNode split(DockNode& node, Side side, float fraction) {
    ImGuiID part = 0;
    ImGuiID rest = 0;
    ImGui::DockBuilderSplitNode(node, direction(side), fraction, &part, &rest);
    node = rest;
    return part;
}

void dock(const char* window, DockNode node) {
    ImGui::DockBuilderDockWindow(window, node);
}

void select_tab(DockNode node, const char* window) {
    if (ImGuiDockNode* const found = ImGui::DockBuilderGetNode(node); found != nullptr) {
        // The window may not exist yet: the id ImGui will give its tab.
        found->SelectedTabId = ImHashStr("#TAB", 0, ImHashStr(window));
    }
}

void end_arrangement(DockNode space) {
    ImGui::DockBuilderFinish(space);
}

} // namespace aurore::editor::kit
