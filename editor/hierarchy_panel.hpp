#pragma once

#include <aurore/scene_io/scene.hpp>

#include <optional>

#include "menu_bar.hpp"

namespace aurore::editor {

class EditHistory;
class SelectionState;

inline constexpr const char* kHierarchyWindow = "Hierarchy";

// What a frame's Hierarchy interaction asks Main to do. The "Frame Selected" context
// entry selects its node through the shared SelectionState and reports the request;
// Main performs the framing.
struct HierarchyActions {
    bool frame_selected = false;
    // A header button (Undo, Redo, Create Entity, Create Directional/Point/Spot Light) or a context
    // menu entry (Duplicate, Rename, Delete: they select their node first, unless it is in the
    // group) asks for its registry command; the editor runs it after the panels (0041:T003).
    std::optional<MenuCommand> command;
};

// Draws the docked "Hierarchy" panel (spec 0012-editor-shell T004,
// R3; extended by spec 0013-editor-inspector-gizmos T005, R3/R4/R5):
// walks `current_scene`'s root entities (those with no `Parent`
// component - M11's `world::Parent`/`world::Children`) and recursively
// renders each entity's `Children` as rows of a tree, with
// selection/highlight, a "Create Entity" button (root, or child of the
// current selection) plus a per-node right-click "Create Child Entity"/
// "Duplicate"/"Frame Selected"/"Delete" context menu (the latter reparenting the deleted
// entity's own children rather than destroying them, plan.md's algorithm), and
// drag-and-drop reparenting via `Scene::set_parent()`/`clear_parent()`.
// A click selects one entity; with Cmd (Ctrl on Windows) it adds it or takes it out, and with Shift
// it selects the visible rows from the last one clicked. A drag that starts on a row of a group
// takes the whole group. While the search field holds words, the entities whose names match them
// show as a flat list instead of the tree.
// Every structural edit made here (create, create child, duplicate, delete, reparent) goes
// through `history`, and a header row offers Undo/Redo (disabled when unavailable).
// Call once per frame, between `kit::begin_frame()` and `kit::end_frame()`.
HierarchyActions draw_hierarchy_panel(scene_io::Scene& current_scene, SelectionState& selection,
                                      EditHistory& history);

} // namespace aurore::editor
