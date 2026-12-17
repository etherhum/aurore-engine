#include "aurore/simulation/display_poses.hpp"

#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/world/physics_eligibility.hpp>

#include <cstdint>
#include <functional>
#include <utility>

namespace aurore::simulation {

namespace {

BodyPose pose_of(const world::Transform& transform) noexcept {
    return {.position = transform.position, .rotation = transform.rotation};
}

float lerp(float from, float to, float alpha) noexcept {
    return from + ((to - from) * alpha);
}

core::Vec3 lerp(const core::Vec3& from, const core::Vec3& to, float alpha) noexcept {
    return from + ((to - from) * alpha);
}

} // namespace

BodyPose blend_pose(const BodyPose& from, const BodyPose& to, float alpha) noexcept {
    if (!(alpha > 0.0F)) {
        return from;
    }
    if (alpha >= 1.0F) {
        return to;
    }
    // q and -q are the same rotation: blend toward the one on the shorter arc.
    const glm::quat target =
        glm::dot(from.rotation, to.rotation) < 0.0F ? -to.rotation : to.rotation;
    const glm::quat mixed = (from.rotation * (1.0F - alpha)) + (target * alpha);
    return {.position = lerp(from.position, to.position, alpha), .rotation = glm::normalize(mixed)};
}

CameraPose blend_camera_pose(const CameraPose& from, const CameraPose& to, float alpha) noexcept {
    if (!(alpha > 0.0F)) {
        return from;
    }
    if (alpha >= 1.0F) {
        return to;
    }
    return {.pivot = lerp(from.pivot, to.pivot, alpha),
            .yaw = lerp(from.yaw, to.yaw, alpha),
            .pitch = lerp(from.pitch, to.pitch, alpha),
            .boom = lerp(from.boom, to.boom, alpha)};
}

std::size_t DisplayPoses::EntityHash::operator()(ecs::Entity entity) const noexcept {
    const auto identity = (static_cast<std::uint64_t>(entity.generation) << 32) | entity.index;
    return std::hash<std::uint64_t>{}(identity);
}

template <typename Visit>
void DisplayPoses::for_each_moved_root(ecs::Registry& registry, ecs::Entity character,
                                       const Visit& visit) {
    if (character != ecs::kNullEntity && registry.valid(character) &&
        registry.has<world::Transform>(character)) {
        visit(character, registry.get<world::Transform>(character));
    }
    for (auto [entity, rigid_body] : ecs::View<world::RigidBody>(registry)) {
        if (rigid_body.motion_type != physics::MotionType::Dynamic || entity == character) {
            continue;
        }
        const auto body = world::classify_physics_body(registry, entity);
        if (body.has_value()) {
            visit(entity, *body->transform);
        }
    }
}

void DisplayPoses::before_tick(ecs::Registry& registry, ecs::Entity character,
                               const CameraSystem* cameras) {
    pending_previous_.clear();
    for_each_moved_root(registry, character,
                        [&](ecs::Entity entity, const world::Transform& transform) {
                            const auto record = records_.find(entity);
                            const BodyPose live = pose_of(transform);
                            // Still at the pose the last tick left it: the tick blends from there.
                            if (record != records_.end() && record->second.current == live) {
                                pending_previous_.emplace(entity, live);
                            }
                        });
    camera_pending_previous_ =
        cameras != nullptr && cameras->active() ? camera_current_ : std::nullopt;
}

void DisplayPoses::after_tick(ecs::Registry& registry, ecs::Entity character,
                              const CameraSystem* cameras) {
    std::unordered_map<ecs::Entity, Record, EntityHash> records;
    for_each_moved_root(registry, character,
                        [&](ecs::Entity entity, const world::Transform& transform) {
                            Record record{.previous = std::nullopt, .current = pose_of(transform)};
                            const auto previous = pending_previous_.find(entity);
                            if (previous != pending_previous_.end()) {
                                record.previous = previous->second;
                            }
                            records.emplace(entity, record);
                        });
    records_ = std::move(records);
    pending_previous_.clear();

    if (cameras != nullptr && cameras->active()) {
        camera_previous_ = camera_pending_previous_;
        camera_current_ = cameras->pose();
    } else {
        camera_previous_.reset();
        camera_current_.reset();
    }
    camera_pending_previous_.reset();
}

world::Transform DisplayPoses::transform(ecs::Entity entity, const world::Transform& live,
                                         float alpha) const {
    const auto record = records_.find(entity);
    if (record == records_.end() || !record->second.previous.has_value() ||
        record->second.current != pose_of(live)) {
        return live;
    }
    const BodyPose blended = blend_pose(*record->second.previous, record->second.current, alpha);
    return {.position = blended.position, .rotation = blended.rotation, .scale = live.scale};
}

std::optional<CameraPose> DisplayPoses::camera(float alpha) const {
    if (!camera_current_.has_value()) {
        return std::nullopt;
    }
    if (!camera_previous_.has_value()) {
        return camera_current_;
    }
    return blend_camera_pose(*camera_previous_, *camera_current_, alpha);
}

void DisplayPoses::reset() noexcept {
    records_.clear();
    pending_previous_.clear();
    camera_previous_.reset();
    camera_current_.reset();
    camera_pending_previous_.reset();
}

} // namespace aurore::simulation
