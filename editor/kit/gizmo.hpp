#pragma once

#include <aurore/core/math.hpp>

#include <cstdint>

#include "layout.hpp"

namespace aurore::editor::kit {

enum class GizmoTool : std::uint8_t { Move, Rotate, Scale };

// The handles of `tool` on `world`, over the image at `area` that the current window shows through
// `view` and `projection` (Vulkan's, with Y down). Changes `world` while a handle is dragged. One
// gizmo a frame.
void gizmo(GizmoTool tool, const core::Mat4& view, const core::Mat4& projection, const Rect& area,
           core::Mat4& world);

// Of the last gizmo() call: the pointer is on a handle; a handle is being dragged.
[[nodiscard]] bool gizmo_hovered();
[[nodiscard]] bool gizmo_active();

} // namespace aurore::editor::kit
