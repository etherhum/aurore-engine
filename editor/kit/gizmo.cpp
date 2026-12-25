#include "gizmo.hpp"

// ImGuizmo.h needs the types of imgui.h before it.
// clang-format off
#include <imgui.h>
#include <ImGuizmo.h>
// clang-format on

#include <glm/gtc/type_ptr.hpp>

namespace aurore::editor::kit {

namespace {

ImGuizmo::OPERATION operation(GizmoTool tool) {
    switch (tool) {
    case GizmoTool::Rotate:
        return ImGuizmo::ROTATE;
    case GizmoTool::Scale:
        return ImGuizmo::SCALE;
    case GizmoTool::Move:
        break;
    }
    return ImGuizmo::TRANSLATE;
}

} // namespace

void gizmo(GizmoTool tool, const core::Mat4& view, const core::Mat4& projection, const Rect& area,
           core::Mat4& world) {
    ImGuizmo::SetDrawlist();
    ImGuizmo::SetRect(area.min_x, area.min_y, area.max_x - area.min_x, area.max_y - area.min_y);
    // ImGuizmo assumes OpenGL's projection: with Vulkan's Y down, vertical drags are inverted and
    // the rotation circles are distorted.
    core::Mat4 y_up = projection;
    y_up[1][1] *= -1.0F;
    ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(y_up), operation(tool),
                         ImGuizmo::WORLD, glm::value_ptr(world));
}

bool gizmo_hovered() {
    return ImGuizmo::IsOver();
}

bool gizmo_active() {
    return ImGuizmo::IsUsing();
}

} // namespace aurore::editor::kit
