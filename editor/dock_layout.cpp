#include "dock_layout.hpp"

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

bool apply_fresh_dock_layout(kit::DockNode space, bool renderer_in_front) {
    if (!kit::begin_arrangement(space)) {
        return false;
    }
    kit::DockNode views = space;
    kit::DockNode inspector = kit::split(views, kit::Side::Left, kSidebarWidthFraction);
    const kit::DockNode hierarchy = kit::split(inspector, kit::Side::Up, kHierarchyHeightFraction);
    const kit::DockNode scene = kit::split(inspector, kit::Side::Down, kSceneHeightFraction);
    // The Assets window is a bottom strip under the viewport tabs (ADR-0022 section 7).
    const kit::DockNode assets = kit::split(views, kit::Side::Down, kAssetsHeightFraction);

    kit::dock("Hierarchy", hierarchy);
    kit::dock("Inspector", inspector);
    kit::dock("Scene", scene);
    kit::dock("Assets", assets);
    // Viewport (unlit) and Renderer (lit) are tabs of the same node, Viewport active by default
    // (ADR-0020 tabs amendment): the tab docked last is in front.
    kit::dock("Renderer", views);
    kit::dock("Viewport", views);
    if (renderer_in_front) {
        kit::select_tab(views, "Renderer");
    }
    kit::end_arrangement(space);
    return true;
}

} // namespace aurore::editor
