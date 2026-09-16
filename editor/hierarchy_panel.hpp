#pragma once

#include <aurore/ecs/entity.hpp>
#include <aurore/scene/scene.hpp>

namespace aurore::editor {

// Draws the docked "Hierarchy" ImGui panel (spec 0012-editor-shell T004,
// R3; extended by spec 0013-editor-inspector-gizmos T005, R3/R4/R5):
// walks `current_scene`'s root entities (those with no `Parent`
// component - M11's `scene::Parent`/`scene::Children`) and recursively
// renders each entity's `Children` as `ImGui::TreeNode`s, with
// selection/highlight, a "Create Entity" button (root, or child of the
// current selection) plus a per-node right-click "Create Child Entity"/
// "Delete" context menu (the latter reparenting the deleted entity's own
// children rather than destroying them, plan.md's algorithm), and
// drag-and-drop reparenting via `Scene::set_parent()`/`clear_parent()`.
// Call once per frame, between `ImGui::NewFrame()` and `ImGui::Render()`.
void draw_hierarchy_panel(scene::Scene& current_scene);

// The entity currently selected in the hierarchy panel (spec
// 0013-editor-inspector-gizmos T003 - the inspector panel's data
// source), or `ecs::kNullEntity` if nothing is selected. Valid only
// after `draw_hierarchy_panel()` has run at least once this session.
[[nodiscard]] ecs::Entity selected_entity();

} // namespace aurore::editor
