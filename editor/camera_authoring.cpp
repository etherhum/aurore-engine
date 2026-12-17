#include "camera_authoring.hpp"

#include <aurore/world/camera_eligibility.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <format>

#include "edit_history.hpp"

namespace aurore::editor {

namespace {

[[nodiscard]] float clamp_finite(float value, float fallback, float low, float high) noexcept {
    return std::clamp(std::isfinite(value) ? value : fallback, low, high);
}

// Applies `after` to the entity's physics and Play components and records it as one entry.
bool apply_and_record(ecs::Registry& registry, EditHistory& history, ecs::Entity entity,
                      const PhysicsState& before, const PhysicsState& after) {
    if (same_physics(before, after)) {
        return false;
    }
    apply_physics(registry, entity, after);
    history.record_physics(entity, before, after);
    return true;
}

} // namespace

void clamp_camera(world::Camera& camera) noexcept {
    const world::Camera defaults{};
    camera.fov_degrees = clamp_finite(camera.fov_degrees, defaults.fov_degrees,
                                      world::kMinCameraFovDegrees, world::kMaxCameraFovDegrees);
    camera.near_plane = clamp_finite(camera.near_plane, defaults.near_plane, kMinCameraNearPlane,
                                     kMaxCameraNearPlane);
    camera.far_plane = std::max(
        clamp_finite(camera.far_plane, defaults.far_plane, kMinCameraNearPlane, kMaxCameraFarPlane),
        camera.near_plane + kMinCameraPlaneGap);
    camera.distance = clamp_finite(camera.distance, defaults.distance, world::kMinCameraDistance,
                                   world::kMaxCameraDistance);
    camera.pivot_height = clamp_finite(camera.pivot_height, defaults.pivot_height, 0.0F,
                                       world::kMaxCameraPivotHeight);
    camera.min_pitch_degrees = clamp_finite(
        camera.min_pitch_degrees, defaults.min_pitch_degrees, -world::kMaxCameraPitchDegrees,
        world::kMaxCameraPitchDegrees - kMinCameraPitchGapDegrees);
    camera.max_pitch_degrees =
        std::max(clamp_finite(camera.max_pitch_degrees, defaults.max_pitch_degrees,
                              -world::kMaxCameraPitchDegrees, world::kMaxCameraPitchDegrees),
                 camera.min_pitch_degrees + kMinCameraPitchGapDegrees);
    camera.sensitivity = clamp_finite(camera.sensitivity, defaults.sensitivity,
                                      kMinCameraSensitivity, world::kMaxCameraSensitivity);
    camera.follow_damping = clamp_finite(camera.follow_damping, defaults.follow_damping, 0.0F,
                                         world::kMaxCameraFollowDamping);
    camera.collision_radius =
        clamp_finite(camera.collision_radius, defaults.collision_radius, kMinCameraCollisionRadius,
                     world::kMaxCameraCollisionRadius);
}

bool add_camera(ecs::Registry& registry, EditHistory& history, ecs::Entity entity) {
    if (!registry.valid(entity) || registry.has<world::Camera>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.camera = world::Camera{};
    return apply_and_record(registry, history, entity, before, after);
}

bool remove_camera(ecs::Registry& registry, EditHistory& history, ecs::Entity entity) {
    if (!registry.valid(entity) || !registry.has<world::Camera>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.camera.reset();
    return apply_and_record(registry, history, entity, before, after);
}

std::optional<std::string> camera_status_message(const ecs::Registry& registry,
                                                 ecs::Entity entity) {
    if (!registry.valid(entity) || !registry.has<world::Camera>(entity)) {
        return std::nullopt;
    }
    const auto classified = world::classify_camera(registry, entity);
    if (!classified.has_value()) {
        return std::string(world::camera_ineligibility_message(classified.error()));
    }
    // The camera Play uses is the eligible one with the lowest entity index; every index below a
    // live entity's is a created record, so generation_of is meaningful for it.
    for (std::uint32_t index = 0; index < entity.index; ++index) {
        const ecs::Entity other{.index = index, .generation = registry.generation_of(index)};
        if (registry.valid(other) && world::classify_camera(registry, other).has_value()) {
            return std::format("Play uses one camera, entity {}; this one is ignored.", index);
        }
    }
    return std::nullopt;
}

} // namespace aurore::editor
