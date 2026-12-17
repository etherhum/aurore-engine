#include <aurore/core/math.hpp>
#include <aurore/world/camera_eligibility.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <algorithm>
#include <cmath>

namespace aurore::world {

bool valid_camera(const Camera& camera) noexcept {
    return core::is_finite(camera.fov_degrees) && core::is_finite(camera.near_plane) &&
           core::is_finite(camera.far_plane) && core::is_finite(camera.distance) &&
           core::is_finite(camera.pivot_height) && core::is_finite(camera.min_pitch_degrees) &&
           core::is_finite(camera.max_pitch_degrees) && core::is_finite(camera.sensitivity) &&
           core::is_finite(camera.follow_damping) && core::is_finite(camera.collision_radius) &&
           camera.fov_degrees >= kMinCameraFovDegrees &&
           camera.fov_degrees <= kMaxCameraFovDegrees && camera.near_plane > 0.0F &&
           camera.far_plane > camera.near_plane && camera.distance >= kMinCameraDistance &&
           camera.distance <= kMaxCameraDistance && camera.pivot_height >= 0.0F &&
           camera.pivot_height <= kMaxCameraPivotHeight &&
           camera.min_pitch_degrees >= -kMaxCameraPitchDegrees &&
           camera.max_pitch_degrees <= kMaxCameraPitchDegrees &&
           camera.min_pitch_degrees < camera.max_pitch_degrees && camera.sensitivity > 0.0F &&
           camera.sensitivity <= kMaxCameraSensitivity && camera.follow_damping >= 0.0F &&
           camera.follow_damping <= kMaxCameraFollowDamping && camera.collision_radius > 0.0F &&
           camera.collision_radius <= kMaxCameraCollisionRadius;
}

std::expected<const Camera*, CameraIneligibility> classify_camera(const ecs::Registry& registry,
                                                                  ecs::Entity entity) {
    if (!registry.has<Camera>(entity)) {
        return std::unexpected(CameraIneligibility::MissingCamera);
    }
    if (registry.has<Parent>(entity) && registry.get<Parent>(entity).parent != ecs::kNullEntity) {
        return std::unexpected(CameraIneligibility::HasParent);
    }
    const auto& camera = registry.get<Camera>(entity);
    if (!valid_camera(camera)) {
        return std::unexpected(CameraIneligibility::InvalidCamera);
    }
    return &camera;
}

std::string_view camera_ineligibility_message(CameraIneligibility reason) noexcept {
    switch (reason) {
    case CameraIneligibility::MissingCamera:
        return "Not a Play camera: the entity has no Camera.";
    case CameraIneligibility::HasParent:
        return "Not a Play camera: cameras must be on root entities (this one has a parent).";
    case CameraIneligibility::InvalidCamera:
        return "Not a Play camera: the Camera has an invalid value.";
    }
    return "Not a Play camera.";
}

PlayCameraChoice choose_play_camera(ecs::Registry& registry) {
    std::vector<std::uint32_t> indices = registry.pool_for<Camera>().entities();
    std::ranges::sort(indices);
    PlayCameraChoice choice;
    for (const std::uint32_t index : indices) {
        const ecs::Entity entity{.index = index, .generation = registry.generation_of(index)};
        const auto classified = classify_camera(registry, entity);
        if (classified.has_value() && choice.chosen == ecs::kNullEntity) {
            choice.chosen = entity;
            continue;
        }
        choice.ignored.push_back(IgnoredCamera{
            .entity = entity,
            .reason = classified.has_value()
                          ? std::nullopt
                          : std::optional<CameraIneligibility>(classified.error()),
        });
    }
    return choice;
}

} // namespace aurore::world
