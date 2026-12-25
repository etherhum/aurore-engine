#pragma once

#include <aurore/core/math.hpp>

#include <cstdint>

#include "layout.hpp"

namespace aurore::editor::kit {

// None: no handles, a click only selects.
enum class GizmoTool : std::uint8_t { None, Move, Rotate, Scale };

struct GizmoOptions {
    GizmoTool tool = GizmoTool::Move;
    bool local = false; // along the axes of `world` and not the world's; scaling always is
    float snap =
        0.0F; // the step from where the drag began, in metres, degrees or a factor; 0: none
};

// The handles of the tool on `world`, over the image at `area` that the current window shows
// through `view` and `projection` (Vulkan's, with Y down). Changes `world` while a handle is
// dragged. `world` must be a rotation and a position without scale: what the axes point to is then
// right, and a scaling gives the factors since the drag began. One gizmo a frame.
void gizmo(const GizmoOptions& options, const core::Mat4& view, const core::Mat4& projection,
           const Rect& area, core::Mat4& world);

// Of the last gizmo() call: the pointer is on a handle; a handle is being dragged.
[[nodiscard]] bool gizmo_hovered();
[[nodiscard]] bool gizmo_active();

} // namespace aurore::editor::kit
