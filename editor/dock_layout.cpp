#include "dock_layout.hpp"

#include "view_toolbar.hpp"

namespace aurore::editor {

namespace {
// Of the whole width, of what the Hierarchy left, and of the height of the view's column.
constexpr float kHierarchyWidth = 0.16F;
constexpr float kInspectorWidth = 0.28F;
constexpr float kBottomHeight = 0.28F;
} // namespace

bool apply_default_layout(kit::DockNode space) {
    if (!kit::begin_arrangement(space)) {
        return false;
    }
    kit::DockNode view = space;
    const kit::DockNode hierarchy = kit::split(view, kit::Side::Left, kHierarchyWidth);
    const kit::DockNode inspector = kit::split(view, kit::Side::Right, kInspectorWidth);
    const kit::DockNode bottom = kit::split(view, kit::Side::Down, kBottomHeight);

    kit::dock("Hierarchy", hierarchy);
    kit::dock("Inspector", inspector);
    kit::dock("Assets", bottom);
    kit::dock("Log", bottom);
    kit::dock("Input", bottom); // only while playing
    kit::select_tab(bottom, "Assets");
    kit::dock(kViewWindow, view);
    kit::end_arrangement(space);
    return true;
}

} // namespace aurore::editor
