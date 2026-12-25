#pragma once

// The tool of the 3D view (0051:T006): what the handles do, along which axes and in which steps.

#include "kit/gizmo.hpp"
#include "user_settings.hpp"

namespace aurore::editor {

struct ToolState {
    kit::GizmoTool tool = kit::GizmoTool::Move;
    bool local_axes = false;
    bool snap = false;
    SnapSteps steps{};
};

// `snap_held`: Cmd, or Ctrl on Windows, snaps for as long as it is down.
[[nodiscard]] constexpr kit::GizmoOptions gizmo_options(const ToolState& state, bool snap_held) {
    kit::GizmoOptions options{.tool = state.tool, .local = state.local_axes};
    if (state.snap || snap_held) {
        switch (state.tool) {
        case kit::GizmoTool::None:
            break;
        case kit::GizmoTool::Move:
            options.snap = state.steps.move;
            break;
        case kit::GizmoTool::Rotate:
            options.snap = state.steps.angle;
            break;
        case kit::GizmoTool::Scale:
            options.snap = state.steps.scale;
            break;
        }
    }
    return options;
}

} // namespace aurore::editor
