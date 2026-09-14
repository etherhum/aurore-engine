#pragma once

#include <aurore/scene/scene.hpp>

namespace aurore::editor {

// Draws the docked "Hierarchy" ImGui panel (spec 0012-editor-shell T004,
// R3): walks `current_scene`'s root entities (those with no `Parent`
// component - M11's `scene::Parent`/`scene::Children`) and recursively
// renders each entity's `Children` as `ImGui::TreeNode`s, with an
// `ImGui::Selectable`-equivalent per row (spec.md's "Open questions"
// recommendation - selection/highlight only, no renaming/reparenting/
// deletion; that is Phase 11b's territory). Call once per frame,
// between `ImGui::NewFrame()` and `ImGui::Render()`.
void draw_hierarchy_panel(scene::Scene& current_scene);

} // namespace aurore::editor
