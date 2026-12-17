#include "aurore/simulation/camera_system.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/world/camera_eligibility.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>

namespace aurore::simulation {
namespace {

constexpr auto kTickSeconds = static_cast<float>(physics::kFixedTickSeconds);
constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0F;

// "entity 4 (\"Player\")", or "entity 4" without a name.
std::string describe(const ecs::Registry& registry, ecs::Entity entity) {
    std::string text = "entity " + std::to_string(entity.index);
    if (registry.has<ecs::Name>(entity)) {
        text += " (\"" + registry.get<ecs::Name>(entity).value + "\")";
    }
    return text;
}

} // namespace

float camera_tick_fraction(float seconds) noexcept {
    if (!(seconds > 0.0F)) {
        return 1.0F;
    }
    return 1.0F - std::exp(-kTickSeconds / seconds);
}

core::Vec3 camera_view_direction(float yaw_radians, float pitch_radians) noexcept {
    const float horizontal = std::cos(pitch_radians);
    return {-std::sin(yaw_radians) * horizontal, -std::sin(pitch_radians),
            -std::cos(yaw_radians) * horizontal};
}

CameraSystem::CameraSystem(ecs::Registry& registry, const physics::PhysicsBackend& backend)
    : registry_(registry), backend_(backend) {}

void CameraSystem::start(ecs::Entity character, float initial_yaw_radians) {
    reset();
    const world::PlayCameraChoice choice = world::choose_play_camera(registry_);
    for (const world::IgnoredCamera& ignored : choice.ignored) {
        if (ignored.reason.has_value()) {
            AURORE_LOG_WARN("Simulation", "Ignoring the camera of {}: {}",
                            describe(registry_, ignored.entity),
                            world::camera_ineligibility_message(*ignored.reason));
        } else {
            AURORE_LOG_WARN(
                "Simulation", "Ignoring the camera of {}: Play uses one camera, the one of {}",
                describe(registry_, ignored.entity), describe(registry_, choice.chosen));
        }
    }
    if (choice.chosen == ecs::kNullEntity) {
        return;
    }
    const world::Camera& camera = registry_.get<world::Camera>(choice.chosen);
    const std::optional<core::Vec3> target = pivot_target(character, camera);
    if (!target.has_value()) {
        return;
    }
    camera_entity_ = choice.chosen;
    camera_ = camera;
    yaw_ = initial_yaw_radians;
    pitch_ = kCameraInitialPitchDegrees * kRadiansPerDegree;
    clamp_pitch(camera);
    pivot_ = *target;
    fit_boom(camera, true);
}

void CameraSystem::apply_look(const input::ActionState& tick_actions) {
    const world::Camera* camera = settings();
    if (camera == nullptr) {
        return;
    }
    yaw_ -= tick_actions.look.x * camera->sensitivity;
    pitch_ -= tick_actions.look.y * camera->sensitivity;
    clamp_pitch(*camera);
}

void CameraSystem::follow(ecs::Entity character) {
    const world::Camera* camera = settings();
    if (camera == nullptr) {
        return;
    }
    // Limits edited since apply_look apply before the camera is placed.
    clamp_pitch(*camera);
    if (const std::optional<core::Vec3> target = pivot_target(character, *camera)) {
        pivot_ += camera_tick_fraction(camera->follow_damping) * (*target - pivot_);
    }
    fit_boom(*camera, false);
}

void CameraSystem::reset() noexcept {
    camera_entity_ = ecs::kNullEntity;
}

std::optional<core::Camera> CameraSystem::view(float aspect) const {
    return view(aspect, pose());
}

std::optional<core::Camera> CameraSystem::view(float aspect, const CameraPose& pose) const {
    if (!active()) {
        return std::nullopt;
    }
    const core::Vec3 direction = camera_view_direction(pose.yaw, pose.pitch);
    core::Camera result;
    result.position = pose.pivot - (pose.boom * direction);
    result.target = result.position + direction;
    result.up = core::Vec3{0.0F, 1.0F, 0.0F};
    result.fov_radians = camera_.fov_degrees * kRadiansPerDegree;
    result.aspect = aspect;
    result.near_plane = camera_.near_plane;
    result.far_plane = camera_.far_plane;
    return result;
}

const world::Camera* CameraSystem::settings() {
    if (!active()) {
        return nullptr;
    }
    const auto classified = world::classify_camera(registry_, camera_entity_);
    if (!classified) {
        AURORE_LOG_WARN("Simulation", "{} is no longer the Play camera: {}",
                        describe(registry_, camera_entity_),
                        registry_.valid(camera_entity_)
                            ? world::camera_ineligibility_message(classified.error())
                            : std::string_view("the entity was deleted."));
        reset();
        return nullptr;
    }
    camera_ = **classified;
    return *classified;
}

void CameraSystem::clamp_pitch(const world::Camera& camera) noexcept {
    pitch_ = std::clamp(pitch_, camera.min_pitch_degrees * kRadiansPerDegree,
                        camera.max_pitch_degrees * kRadiansPerDegree);
}

void CameraSystem::fit_boom(const world::Camera& camera, bool snap) {
    const physics::SphereCast cast{
        .origin = pivot_,
        .direction = -camera_view_direction(yaw_, pitch_),
        .max_distance = camera.distance,
        .radius = camera.collision_radius,
    };
    float target = camera.distance;
    if (const std::optional<physics::SphereCastHit> hit = backend_.cast_sphere(cast)) {
        target = std::min(hit->distance, target);
    }
    if (snap || target < boom_) {
        boom_ = target;
    } else {
        boom_ += camera_tick_fraction(kCameraReturnSeconds) * (target - boom_);
    }
    boom_ = std::max(boom_, 0.0F);
}

std::optional<core::Vec3> CameraSystem::pivot_target(ecs::Entity character,
                                                     const world::Camera& camera) const {
    if (!registry_.valid(character) || !registry_.has<world::Transform>(character)) {
        return std::nullopt;
    }
    const core::Vec3 target = registry_.get<world::Transform>(character).position +
                              core::Vec3{0.0F, camera.pivot_height, 0.0F};
    // A non-finite position (an edit the character system also refuses) is not followed.
    if (!std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(target.z)) {
        return std::nullopt;
    }
    return target;
}

} // namespace aurore::simulation
