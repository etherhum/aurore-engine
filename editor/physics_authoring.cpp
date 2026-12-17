#include "physics_authoring.hpp"

#include <aurore/core/math.hpp>
#include <aurore/world/physics_eligibility.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <variant>

#include "edit_history.hpp"

namespace aurore::editor {

namespace {

[[nodiscard]] float clamp_finite(float value, float fallback, float low, float high) noexcept {
    return std::clamp(std::isfinite(value) ? value : fallback, low, high);
}

[[nodiscard]] core::Vec3 entity_scale(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<world::Transform>(entity) ? registry.get<world::Transform>(entity).scale
                                                  : core::Vec3{1.0F, 1.0F, 1.0F};
}

// Applies `after` to the entity's physics components and records the change as one entry.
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

ColliderShapeKind collider_shape_kind(const world::Collider& collider) noexcept {
    return std::holds_alternative<physics::SphereShape>(collider.shape) ? ColliderShapeKind::Sphere
                                                                        : ColliderShapeKind::Box;
}

void clamp_rigid_body(world::RigidBody& rigid_body) noexcept {
    const world::RigidBody defaults{};
    rigid_body.mass = clamp_finite(rigid_body.mass, defaults.mass, kMinMass, kMaxMass);
    rigid_body.friction = clamp_finite(rigid_body.friction, defaults.friction, 0.0F, kMaxFriction);
    rigid_body.restitution =
        clamp_finite(rigid_body.restitution, defaults.restitution, 0.0F, kMaxRestitution);
}

void clamp_collider(world::Collider& collider) noexcept {
    for (int axis = 0; axis < 3; ++axis) {
        collider.center[axis] =
            clamp_finite(collider.center[axis], 0.0F, -kMaxColliderCenter, kMaxColliderCenter);
    }
    if (auto* box = std::get_if<physics::BoxShape>(&collider.shape)) {
        for (int axis = 0; axis < 3; ++axis) {
            box->half_extents[axis] = clamp_finite(box->half_extents[axis], kDefaultColliderSize,
                                                   kMinColliderSize, kMaxColliderSize);
        }
    } else if (auto* sphere = std::get_if<physics::SphereShape>(&collider.shape)) {
        sphere->radius =
            clamp_finite(sphere->radius, kDefaultColliderSize, kMinColliderSize, kMaxColliderSize);
    }
}

void clamp_character(world::CharacterController& controller) noexcept {
    const world::CharacterController defaults{};
    controller.radius =
        clamp_finite(controller.radius, defaults.radius, kMinCharacterRadius, kMaxCharacterRadius);
    controller.height = std::max(clamp_finite(controller.height, defaults.height,
                                              2.0F * kMinCharacterRadius, kMaxCharacterHeight),
                                 2.0F * controller.radius);
    controller.walk_speed = clamp_finite(controller.walk_speed, defaults.walk_speed, 0.0F,
                                         world::kMaxCharacterWalkSpeed);
    controller.jump_height =
        clamp_finite(controller.jump_height, defaults.jump_height, 0.0F, kMaxCharacterJumpHeight);
    controller.max_slope_degrees =
        clamp_finite(controller.max_slope_degrees, defaults.max_slope_degrees,
                     kMinCharacterSlopeDegrees, kMaxCharacterSlopeDegrees);
    controller.step_height =
        clamp_finite(controller.step_height, defaults.step_height, 0.0F, kMaxCharacterStepHeight);
}

std::optional<assets::MeshBounds> entity_mesh_bounds(const ecs::Registry& registry,
                                                     const assets::AssetManager& asset_manager,
                                                     ecs::Entity entity) {
    if (!registry.valid(entity) || !registry.has<world::MeshRenderer>(entity)) {
        return std::nullopt;
    }
    const auto& renderer = registry.get<world::MeshRenderer>(entity);
    const assets::MeshAsset* mesh = asset_manager.find(renderer.mesh);
    if (mesh == nullptr) {
        return std::nullopt;
    }
    const std::optional<assets::SubMesh> sub_mesh =
        assets::find_sub_mesh(*mesh, renderer.first_index);
    if (!sub_mesh || !sub_mesh->bounds.valid || !core::is_finite(sub_mesh->bounds.min) ||
        !core::is_finite(sub_mesh->bounds.max) ||
        glm::any(glm::greaterThan(sub_mesh->bounds.min, sub_mesh->bounds.max))) {
        return std::nullopt;
    }
    return sub_mesh->bounds;
}

world::Collider fit_collider(const std::optional<assets::MeshBounds>& bounds,
                             const core::Vec3& scale, ColliderShapeKind kind) {
    core::Vec3 center{0.0F};
    core::Vec3 half_extents{kDefaultColliderSize};
    if (bounds.has_value() && bounds->valid && core::is_finite(scale)) {
        const core::Vec3 fitted_center = (bounds->min + bounds->max) * 0.5F * scale;
        const core::Vec3 fitted_half = (bounds->max - bounds->min) * 0.5F * glm::abs(scale);
        if (core::is_finite(fitted_center) && core::is_finite(fitted_half)) {
            center = fitted_center;
            half_extents = fitted_half;
        }
    }
    world::Collider collider{.center = center,
                             .shape = physics::BoxShape{.half_extents = half_extents}};
    if (kind == ColliderShapeKind::Sphere) {
        collider.shape = physics::SphereShape{
            .radius = std::max({half_extents.x, half_extents.y, half_extents.z})};
    }
    clamp_collider(collider);
    return collider;
}

world::Collider with_shape_kind(const world::Collider& collider, ColliderShapeKind kind) {
    if (collider_shape_kind(collider) == kind) {
        return collider;
    }
    world::Collider result = collider;
    if (const auto* box = std::get_if<physics::BoxShape>(&collider.shape)) {
        result.shape = physics::SphereShape{
            .radius = std::max({box->half_extents.x, box->half_extents.y, box->half_extents.z})};
    } else if (const auto* sphere = std::get_if<physics::SphereShape>(&collider.shape)) {
        result.shape = physics::BoxShape{.half_extents = core::Vec3{sphere->radius}};
    }
    clamp_collider(result);
    return result;
}

bool add_rigid_body(ecs::Registry& registry, EditHistory& history, ecs::Entity entity) {
    if (!registry.valid(entity) || registry.has<world::RigidBody>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.rigid_body = world::RigidBody{};
    return apply_and_record(registry, history, entity, before, after);
}

bool add_collider(ecs::Registry& registry, const assets::AssetManager& asset_manager,
                  EditHistory& history, ecs::Entity entity, ColliderShapeKind kind) {
    if (!registry.valid(entity) || registry.has<world::Collider>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.collider = fit_collider(entity_mesh_bounds(registry, asset_manager, entity),
                                  entity_scale(registry, entity), kind);
    return apply_and_record(registry, history, entity, before, after);
}

bool remove_rigid_body(ecs::Registry& registry, EditHistory& history, ecs::Entity entity) {
    if (!registry.valid(entity) || !registry.has<world::RigidBody>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.rigid_body.reset();
    return apply_and_record(registry, history, entity, before, after);
}

bool remove_collider(ecs::Registry& registry, EditHistory& history, ecs::Entity entity) {
    if (!registry.valid(entity) || !registry.has<world::Collider>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.collider.reset();
    return apply_and_record(registry, history, entity, before, after);
}

bool set_collider_shape(ecs::Registry& registry, EditHistory& history, ecs::Entity entity,
                        ColliderShapeKind kind) {
    if (!registry.valid(entity) || !registry.has<world::Collider>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.collider = with_shape_kind(*before.collider, kind);
    return apply_and_record(registry, history, entity, before, after);
}

bool set_motion_type(ecs::Registry& registry, EditHistory& history, ecs::Entity entity,
                     physics::MotionType motion_type) {
    if (!registry.valid(entity) || !registry.has<world::RigidBody>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.rigid_body->motion_type = motion_type;
    return apply_and_record(registry, history, entity, before, after);
}

bool fit_collider_to_mesh(ecs::Registry& registry, const assets::AssetManager& asset_manager,
                          EditHistory& history, ecs::Entity entity) {
    if (!registry.valid(entity) || !registry.has<world::Collider>(entity) ||
        !registry.has<world::MeshRenderer>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.collider =
        fit_collider(entity_mesh_bounds(registry, asset_manager, entity),
                     entity_scale(registry, entity), collider_shape_kind(*before.collider));
    return apply_and_record(registry, history, entity, before, after);
}

bool add_character_controller(ecs::Registry& registry, EditHistory& history, ecs::Entity entity) {
    if (!registry.valid(entity) || registry.has<world::CharacterController>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.character_controller = world::CharacterController{};
    return apply_and_record(registry, history, entity, before, after);
}

bool remove_character_controller(ecs::Registry& registry, EditHistory& history,
                                 ecs::Entity entity) {
    if (!registry.valid(entity) || !registry.has<world::CharacterController>(entity)) {
        return false;
    }
    const PhysicsState before = capture_physics(registry, entity);
    PhysicsState after = before;
    after.character_controller.reset();
    return apply_and_record(registry, history, entity, before, after);
}

std::optional<std::string> character_status_message(const ecs::Registry& registry,
                                                    ecs::Entity entity) {
    if (!registry.valid(entity) || !registry.has<world::CharacterController>(entity)) {
        return std::nullopt;
    }
    const auto classified = world::classify_character(registry, entity);
    if (!classified.has_value()) {
        return std::string(world::character_ineligibility_message(classified.error()));
    }
    // The character Play uses is the eligible one with the lowest entity index; every index
    // below a live entity's is a created record, so generation_of is meaningful for it.
    for (std::uint32_t index = 0; index < entity.index; ++index) {
        const ecs::Entity other{index, registry.generation_of(index)};
        if (registry.valid(other) && registry.has<world::CharacterController>(other) &&
            world::classify_character(registry, other).has_value()) {
            return std::format("Play uses one character, entity {}; this one is ignored.", index);
        }
    }
    return std::nullopt;
}

std::optional<std::string_view> physics_status_message(const ecs::Registry& registry,
                                                       ecs::Entity entity) {
    if (!registry.valid(entity) ||
        (!registry.has<world::RigidBody>(entity) && !registry.has<world::Collider>(entity))) {
        return std::nullopt;
    }
    const auto classified = world::classify_physics_body(registry, entity);
    if (classified.has_value()) {
        return std::nullopt;
    }
    return world::physics_ineligibility_message(classified.error());
}

} // namespace aurore::editor
