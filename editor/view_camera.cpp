#include "view_camera.hpp"

#include <algorithm>
#include <glm/glm.hpp>

#include "frame_selection.hpp"

namespace aurore::editor {

namespace {

constexpr float kTurnSpeed = 0.005F; // radians per unit
constexpr float kPanSpeed = 0.0015F;
// Flying crosses the distance to the target in a second, as pan and zoom follow it: slow at an
// object, quick over a terrain.
constexpr float kMinFlySpeed = 2.0F; // metres per second
constexpr float kFastFactor = 4.0F;
constexpr float kLongestFrame = 0.1F; // seconds: a stall is not a jump

void fly(OrbitCameraState& orbit, const ViewCameraInput& input) {
    const core::Vec3 eye = orbit.position();
    // To look right the target goes right, so the camera, seen from the target, goes left.
    orbit.yaw -= input.mouse_dx * kTurnSpeed;
    orbit.pitch =
        std::clamp(orbit.pitch + (input.mouse_dy * kTurnSpeed), kOrbitMinPitch, kOrbitMaxPitch);
    orbit.target += eye - orbit.position(); // the camera stays where it is

    const core::Vec3 forward = glm::normalize(orbit.target - eye);
    const core::Vec3 right = glm::normalize(glm::cross(forward, core::Vec3{0.0F, 1.0F, 0.0F}));
    const core::Vec3 way = (forward * input.forward) + (right * input.right);
    if (const float length = glm::length(way); length > 0.0F) {
        const float speed =
            std::max(kMinFlySpeed, orbit.distance) * (input.fast ? kFastFactor : 1.0F);
        orbit.target += way * (speed * std::clamp(input.seconds, 0.0F, kLongestFrame) / length);
    }
}

} // namespace

void ViewCamera::update(OrbitCameraState& orbit, const ViewCameraInput& input) {
    const bool moves = input.right != 0.0F || input.forward != 0.0F;
    flying_ = input.right_down && (flying_ || (input.in_view && moves));
    if (flying_) {
        fly(orbit, input);
        return;
    }
    if (!input.in_view) {
        return;
    }
    if (input.right_down) {
        // Inverted, as one grabs the world in Blender or Maya (human feedback 2026-09-15).
        orbit.yaw += input.mouse_dx * kTurnSpeed;
        orbit.pitch =
            std::clamp(orbit.pitch + (input.mouse_dy * kTurnSpeed), kOrbitMinPitch, kOrbitMaxPitch);
    }
    if (input.middle_down) {
        const core::Vec3 forward = glm::normalize(orbit.target - orbit.position());
        const core::Vec3 right = glm::normalize(glm::cross(forward, core::Vec3{0.0F, 1.0F, 0.0F}));
        const core::Vec3 up = glm::cross(right, forward);
        orbit.target +=
            (-right * input.mouse_dx + up * input.mouse_dy) * kPanSpeed * orbit.distance;
    }
    orbit.distance = orbit_zoom(orbit.distance, input.wheel);
}

} // namespace aurore::editor
