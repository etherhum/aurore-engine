#include "dock_layout.hpp"

// DockBuilder is ImGui's documented-but-internal docking layout API.
#include <imgui_internal.h>

namespace aurore::editor {

namespace {
constexpr float kSidebarWidthFraction = 0.22F;
constexpr float kHierarchyHeightFraction = 0.38F;
constexpr float kSceneHeightFraction = 0.25F;
} // namespace

bool apply_fresh_dock_layout(ImGuiID dockspace_id) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    if (dockspace_id == 0 || viewport == nullptr || !(viewport->WorkSize.x >= 1.0F) ||
        !(viewport->WorkSize.y >= 1.0F)) {
        return false;
    }

    ImGui::DockBuilderRemoveNode(dockspace_id);
    ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodePos(dockspace_id, viewport->WorkPos);
    ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->WorkSize);

    ImGuiID sidebar = 0;
    ImGuiID center = 0;
    ImGui::DockBuilderSplitNode(dockspace_id, ImGuiDir_Left, kSidebarWidthFraction, &sidebar,
                                &center);
    ImGuiID hierarchy = 0;
    ImGuiID below_hierarchy = 0;
    ImGui::DockBuilderSplitNode(sidebar, ImGuiDir_Up, kHierarchyHeightFraction, &hierarchy,
                                &below_hierarchy);
    ImGuiID scene = 0;
    ImGuiID inspector = 0;
    ImGui::DockBuilderSplitNode(below_hierarchy, ImGuiDir_Down, kSceneHeightFraction, &scene,
                                &inspector);

    ImGui::DockBuilderDockWindow("Hierarchy", hierarchy);
    ImGui::DockBuilderDockWindow("Inspector", inspector);
    ImGui::DockBuilderDockWindow("Scene", scene);
    ImGui::DockBuilderDockWindow("Viewport", center);
    ImGui::DockBuilderFinish(dockspace_id);
    return true;
}

} // namespace aurore::editor
