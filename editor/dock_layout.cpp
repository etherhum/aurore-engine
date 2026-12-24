#include "dock_layout.hpp"

// DockBuilder is ImGui's documented-but-internal docking layout API.
#include <imgui_internal.h>

namespace aurore::editor {

namespace {
constexpr float kSidebarWidthFraction = 0.22F;
constexpr float kHierarchyHeightFraction = 0.38F;
// The Scene window also holds the Environment section (0024:T004): it needs about twice the
// height the file and status lines alone did. Only a fresh layout is built from these (a saved
// layout is never replaced).
constexpr float kSceneHeightFraction = 0.52F;
constexpr float kAssetsHeightFraction = 0.28F;
} // namespace

bool apply_fresh_dock_layout(ImGuiID dockspace_id, bool renderer_in_front) {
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
    // The Assets window is a bottom strip under the viewport tabs (ADR-0022 section 7).
    ImGuiID assets = 0;
    ImGuiID viewport_tabs = 0;
    ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, kAssetsHeightFraction, &assets,
                                &viewport_tabs);

    ImGui::DockBuilderDockWindow("Hierarchy", hierarchy);
    ImGui::DockBuilderDockWindow("Inspector", inspector);
    ImGui::DockBuilderDockWindow("Scene", scene);
    ImGui::DockBuilderDockWindow("Assets", assets);
    // Viewport (unlit) and Renderer (lit) are tabs of the same node, Viewport active by default
    // (ADR-0020 tabs amendment). ImGui selects the tab docked last (observed, not documented),
    // so the Viewport goes second.
    ImGui::DockBuilderDockWindow("Renderer", viewport_tabs);
    ImGui::DockBuilderDockWindow("Viewport", viewport_tabs);
    if (ImGuiDockNode* node = ImGui::DockBuilderGetNode(viewport_tabs);
        renderer_in_front && node != nullptr) {
        // The windows do not exist yet: the id ImGui will give this one's tab.
        node->SelectedTabId = ImHashStr("#TAB", 0, ImHashStr("Renderer"));
    }
    ImGui::DockBuilderFinish(dockspace_id);
    return true;
}

} // namespace aurore::editor
