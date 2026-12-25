#include "gizmo.hpp"

// ImGuizmo.h needs the types of imgui.h before it.
// clang-format off
#include <imgui.h>
#include <ImGuizmo.h>
// clang-format on

#include <array>
#include <glm/gtc/type_ptr.hpp>

namespace aurore::editor::kit {

namespace {

ImGuizmo::OPERATION operation(GizmoTool tool) {
    switch (tool) {
    case GizmoTool::Rotate:
        return ImGuizmo::ROTATE;
    case GizmoTool::Scale:
        return ImGuizmo::SCALE;
    case GizmoTool::None:
    case GizmoTool::Move:
        break;
    }
    return ImGuizmo::TRANSLATE;
}

} // namespace

void gizmo(const GizmoOptions& options, const core::Mat4& view, const core::Mat4& projection,
           const Rect& area, core::Mat4& world) {
    if (options.tool == GizmoTool::None) {
        return;
    }
    ImGuizmo::SetDrawlist();
    ImGuizmo::SetRect(area.min_x, area.min_y, area.max_x - area.min_x, area.max_y - area.min_y);
    // ImGuizmo assumes OpenGL's projection: with Vulkan's Y down, vertical drags are inverted and
    // the rotation circles are distorted.
    core::Mat4 y_up = projection;
    y_up[1][1] *= -1.0F;
    const std::array<float, 3> snap = {options.snap, options.snap, options.snap};
    ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(y_up), operation(options.tool),
                         options.local ? ImGuizmo::LOCAL : ImGuizmo::WORLD, glm::value_ptr(world),
                         nullptr, options.snap > 0.0F ? snap.data() : nullptr);
}

bool gizmo_hovered() {
    return ImGuizmo::IsOver();
}

bool gizmo_active() {
    return ImGuizmo::IsUsing();
}

} // namespace aurore::editor::kit
