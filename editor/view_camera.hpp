#pragma once

// How the pointer and the keys move the camera of the 3D view (0051:T006): orbit, pan, zoom and
// fly. Without ImGui, so the tests drive it.

#include "automation_commands.hpp"

namespace aurore::editor {

struct ViewCameraInput {
    // The pointer is over the view, and nothing else (a Play that holds the mouse) owns it.
    bool in_view = false;
    bool right_down = false;
    bool middle_down = false;
    // Since the last frame, in window units: the same hand motion turns the camera as much on a
    // Retina display.
    float mouse_dx = 0.0F;
    float mouse_dy = 0.0F;
    float wheel = 0.0F;
    // D minus A, and W minus S: -1, 0 or 1. Zero while text is typed.
    float right = 0.0F;
    float forward = 0.0F;
    bool fast = false; // Shift
    float seconds = 0.0F;
};

class ViewCamera {
public:
    // The right button orbits around the target, the middle one pans and the wheel zooms. W, A, S
    // or D pressed while the right button is held starts to fly: from then on the camera turns on
    // the spot, until the button is up, even when the pointer leaves the view.
    void update(OrbitCameraState& orbit, const ViewCameraInput& input);

    [[nodiscard]] bool flying() const noexcept {
        return flying_;
    }

private:
    bool flying_ = false;
};

} // namespace aurore::editor
