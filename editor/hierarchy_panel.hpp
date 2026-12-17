#pragma once

#include <aurore/scene_io/scene.hpp>

#include <optional>

#include "menu_bar.hpp"

namespace aurore::editor {

class EditHistory;
class SelectionState;

// What a frame's Hierarchy interaction asks Main to do. The "Frame Selected" context
// entry selects its node through the shared SelectionState and reports the request;
// Main performs the framing.
struct HierarchyActions {
    bool frame_selected = false;
    // A header button (Undo, Redo, Create Entity, Create Directional/Point Light) asks for its
    // registry command; the editor runs it after the panels (0041:T003).
    std::optional<MenuCommand> command;
};

// Draws the docked "Hierarchy" ImGui panel (spec 0012-editor-shell T004,
// R3; extended by spec 0013-editor-inspector-gizmos T005, R3/R4/R5):
// walks `current_scene`'s root entities (those with no `Parent`
// component - M11's `world::Parent`/`world::Children`) and recursively
// renders each entity's `Children` as `ImGui::TreeNode`s, with
// selection/highlight, a "Create Entity" button (root, or child of the
// current selection) plus a per-node right-click "Create Child Entity"/
// "Duplicate"/"Frame Selected"/"Delete" context menu (the latter reparenting the deleted
// entity's own children rather than destroying them, plan.md's algorithm), and
// drag-and-drop reparenting via `Scene::set_parent()`/`clear_parent()`.
// Every structural edit made here (create, create child, duplicate, delete, reparent) goes
// through `history`, and a header row offers Undo/Redo (disabled when unavailable).
// Call once per frame, between `ImGui::NewFrame()` and `ImGui::Render()`.
HierarchyActions draw_hierarchy_panel(scene_io::Scene& current_scene, SelectionState& selection,
                                      EditHistory& history);

} // namespace aurore::editor
