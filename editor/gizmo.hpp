#pragma once

#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/scene_io/scene.hpp>

#include "kit/gizmo.hpp"
#include "kit/layout.hpp"

namespace aurore::editor {

class EditHistory;

// Draws the translate/rotate/scale gizmo over `selected`'s
// current world position, scoped to the given screen rectangle - the
// viewport panel's own image rect, not the whole application window
// (spec 0013-editor-inspector-gizmos T004, R2; plan.md's "Risks" flags
// this as the detail to get right). No-op if `selected` is invalid or
// lacks a `Transform`/`WorldTransform` (nothing to manipulate; returns false).
//
// A drag changes only what the tool is for: the position, the rotation or the scale of its
// `Transform`, in the space of its parent. The handles have the rotation of the entity, or of the
// world, and never the skew that a parent with unequal scales gives.
//
// Must be called while the viewport panel's own window is still
// the current one: the gizmo is drawn into it.
// A drag is one history entry: its start opens a transform interaction in `history` and its
// end (or the selection becoming invalid mid-drag) records it.
// Returns whether the pointer belongs to the gizmo after this call's submission
// (hovering a handle or manipulating), so viewport picking can exclude it.
[[nodiscard]] bool draw_viewport_gizmo(scene_io::Scene& current_scene, ecs::Entity selected,
                                       const core::Mat4& view, const core::Mat4& projection,
                                       const kit::Rect& area, const kit::GizmoOptions& options,
                                       EditHistory& history);

} // namespace aurore::editor
