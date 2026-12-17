#pragma once

#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/scene_io/scene.hpp>

namespace aurore::editor {

class EditHistory;

// Draws the ImGuizmo translate/rotate/scale gizmo over `selected`'s
// current world position, scoped to the given screen rectangle - the
// viewport panel's own image rect, not the whole application window
// (spec 0013-editor-inspector-gizmos T004, R2; plan.md's "Risks" flags
// this as the detail to get right). No-op if `selected` is invalid or
// lacks a `Transform`/`WorldTransform` (nothing to manipulate; returns false).
//
// On a detected change (`ImGuizmo::IsUsing()`), converts the gizmo's
// resulting *world* matrix back into `selected`'s parent-relative
// *local* `Transform` (`local = inverse(parent_world) * new_world` if
// `selected` has a `Parent`, otherwise `local = new_world` directly -
// research.md Question 4) and writes it back.
//
// A keyboard shortcut (T/E/R, mirrors ImGuizmo's own documented
// example) toggles translate/rotate/scale mode, persisted across calls
// in a file-local static. This operation mode is independent of the
// main-owned SelectionState (single-window, single-selection editor).
//
// Must be called while the viewport panel's own ImGui window is still
// the current one (`ImGuizmo::SetDrawlist()` targets whatever window
// is current) - i.e. between that window's `Begin()` and `End()`.
// A drag is one history entry: its start opens a transform interaction in `history` and its
// end (or the selection becoming invalid mid-drag) records it.
// Returns whether the pointer belongs to the gizmo after this call's submission
// (hovering a handle or manipulating), so viewport picking can exclude it.
[[nodiscard]] bool draw_viewport_gizmo(scene_io::Scene& current_scene, ecs::Entity selected,
                                       const core::Mat4& view, const core::Mat4& projection,
                                       float rect_x, float rect_y, float rect_width,
                                       float rect_height, EditHistory& history);

} // namespace aurore::editor
