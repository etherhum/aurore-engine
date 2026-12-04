#include <aurore/scene/camera_eligibility.hpp>
#include <aurore/scene/hierarchy_components.hpp>

#include <algorithm>
#include <cmath>

namespace aurore::scene {

bool valid_camera(const ecs::Camera& camera) noexcept {
    const auto finite = [](float value) noexcept { return std::isfinite(value); };
    return finite(camera.fov_degrees) && finite(camera.near_plane) && finite(camera.far_plane) &&
           finite(camera.distance) && finite(camera.pivot_height) &&
           finite(camera.min_pitch_degrees) && finite(camera.max_pitch_degrees) &&
           finite(camera.sensitivity) && finite(camera.follow_damping) &&
           finite(camera.collision_radius) && camera.fov_degrees >= ecs::kMinCameraFovDegrees &&
           camera.fov_degrees <= ecs::kMaxCameraFovDegrees && camera.near_plane > 0.0F &&
           camera.far_plane > camera.near_plane && camera.distance >= ecs::kMinCameraDistance &&
           camera.distance <= ecs::kMaxCameraDistance && camera.pivot_height >= 0.0F &&
           camera.pivot_height <= ecs::kMaxCameraPivotHeight &&
           camera.min_pitch_degrees >= -ecs::kMaxCameraPitchDegrees &&
           camera.max_pitch_degrees <= ecs::kMaxCameraPitchDegrees &&
           camera.min_pitch_degrees < camera.max_pitch_degrees && camera.sensitivity > 0.0F &&
           camera.sensitivity <= ecs::kMaxCameraSensitivity && camera.follow_damping >= 0.0F &&
           camera.follow_damping <= ecs::kMaxCameraFollowDamping &&
           camera.collision_radius > 0.0F &&
           camera.collision_radius <= ecs::kMaxCameraCollisionRadius;
}

std::expected<const ecs::Camera*, CameraIneligibility>
classify_camera(const ecs::Registry& registry, ecs::Entity entity) {
    if (!registry.has<ecs::Camera>(entity)) {
        return std::unexpected(CameraIneligibility::MissingCamera);
    }
    if (registry.has<Parent>(entity) && registry.get<Parent>(entity).parent != ecs::kNullEntity) {
        return std::unexpected(CameraIneligibility::HasParent);
    }
    const auto& camera = registry.get<ecs::Camera>(entity);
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
    std::vector<std::uint32_t> indices = registry.pool_for<ecs::Camera>().entities();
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

} // namespace aurore::scene
