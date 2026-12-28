#include <aurore/core/math.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/physics_eligibility.hpp>

#include <cmath>
#include <variant>

namespace aurore::world {
namespace {

bool valid_shape(const physics::Shape& shape) noexcept {
    if (const auto* box = std::get_if<physics::BoxShape>(&shape)) {
        const auto& extents = box->half_extents;
        return core::is_finite(extents) && extents.x > 0.0F && extents.y > 0.0F && extents.z > 0.0F;
    }
    const float radius = std::get<physics::SphereShape>(shape).radius;
    return std::isfinite(radius) && radius > 0.0F;
}

} // namespace

bool valid_physics_transform(const Transform& transform) noexcept {
    // Component checks avoid float-norm underflow/overflow. The backend normalizes every finite
    // nonzero quaternion using double intermediates.
    const glm::quat& rotation = transform.rotation;
    return core::is_finite(transform.position) && core::is_finite(rotation) &&
           (rotation.x != 0.0F || rotation.y != 0.0F || rotation.z != 0.0F || rotation.w != 0.0F);
}

bool valid_rigid_body(const RigidBody& rigid_body) noexcept {
    if (!std::isfinite(rigid_body.friction) || rigid_body.friction < 0.0F ||
        !std::isfinite(rigid_body.restitution) || rigid_body.restitution < 0.0F ||
        rigid_body.restitution > 1.0F) {
        return false;
    }
    switch (rigid_body.motion_type) {
    case physics::MotionType::Static:
    case physics::MotionType::Kinematic:
        return true;
    case physics::MotionType::Dynamic:
        return std::isfinite(rigid_body.mass) && rigid_body.mass > 0.0F;
    }
    return false;
}

bool valid_collider(const Collider& collider) noexcept {
    return core::is_finite(collider.center) && valid_shape(collider.shape);
}

std::expected<PhysicsComponents, PhysicsIneligibility>
classify_physics_body(const ecs::Registry& registry, ecs::Entity entity) {
    if (!registry.has<Transform>(entity)) {
        return std::unexpected(PhysicsIneligibility::MissingTransform);
    }
    if (registry.has<Parent>(entity) && registry.get<Parent>(entity).parent != ecs::kNullEntity) {
        return std::unexpected(PhysicsIneligibility::HasParent);
    }
    if (registry.has<CharacterController>(entity)) {
        return std::unexpected(PhysicsIneligibility::HasCharacterController);
    }
    if (!registry.has<RigidBody>(entity)) {
        return std::unexpected(PhysicsIneligibility::MissingRigidBody);
    }
    if (!registry.has<Collider>(entity)) {
        return std::unexpected(PhysicsIneligibility::MissingCollider);
    }
    const auto& transform = registry.get<Transform>(entity);
    const auto& rigid_body = registry.get<RigidBody>(entity);
    const auto& collider = registry.get<Collider>(entity);
    if (!valid_physics_transform(transform)) {
        return std::unexpected(PhysicsIneligibility::InvalidTransform);
    }
    if (!valid_rigid_body(rigid_body)) {
        return std::unexpected(PhysicsIneligibility::InvalidRigidBody);
    }
    if (!valid_collider(collider)) {
        return std::unexpected(PhysicsIneligibility::InvalidCollider);
    }
    return PhysicsComponents{
        .transform = &transform, .rigid_body = &rigid_body, .collider = &collider};
}

std::string_view physics_ineligibility_message(PhysicsIneligibility reason) noexcept {
    switch (reason) {
    case PhysicsIneligibility::MissingTransform:
        return "Not simulated: the entity has no Transform.";
    case PhysicsIneligibility::HasParent:
        return "Not simulated: physics bodies must be root entities (this one has a parent).";
    case PhysicsIneligibility::HasCharacterController:
        return "Not simulated as a body: the entity is a character (its Character Controller is "
               "its collision).";
    case PhysicsIneligibility::MissingRigidBody:
        return "Not simulated: a Collider needs a Rigid Body (use Static for scenery).";
    case PhysicsIneligibility::MissingCollider:
        return "Not simulated: a Rigid Body needs a Collider.";
    case PhysicsIneligibility::InvalidTransform:
        return "Not simulated: the Transform position or rotation is not a valid number.";
    case PhysicsIneligibility::InvalidRigidBody:
        return "Not simulated: the Rigid Body has an invalid value (friction, restitution or "
               "mass).";
    case PhysicsIneligibility::InvalidCollider:
        return "Not simulated: the Collider has an invalid size or centre.";
    }
    return "Not simulated.";
}

bool valid_character_controller(const CharacterController& controller) noexcept {
    return core::is_finite(controller.radius) && core::is_finite(controller.height) &&
           core::is_finite(controller.walk_speed) && core::is_finite(controller.run_speed) &&
           core::is_finite(controller.acceleration) && core::is_finite(controller.jump_height) &&
           core::is_finite(controller.max_slope_degrees) &&
           core::is_finite(controller.step_height) && controller.radius > 0.0F &&
           controller.height >= 2.0F * controller.radius && controller.walk_speed >= 0.0F &&
           controller.walk_speed <= kMaxCharacterSpeed && controller.run_speed >= 0.0F &&
           controller.run_speed <= kMaxCharacterSpeed && controller.acceleration >= 0.0F &&
           controller.jump_height >= 0.0F && controller.max_slope_degrees > 0.0F &&
           controller.max_slope_degrees < 90.0F && controller.step_height >= 0.0F;
}

std::expected<CharacterComponents, CharacterIneligibility>
classify_character(const ecs::Registry& registry, ecs::Entity entity) {
    if (!registry.has<Transform>(entity)) {
        return std::unexpected(CharacterIneligibility::MissingTransform);
    }
    if (registry.has<Parent>(entity) && registry.get<Parent>(entity).parent != ecs::kNullEntity) {
        return std::unexpected(CharacterIneligibility::HasParent);
    }
    if (!registry.has<CharacterController>(entity)) {
        return std::unexpected(CharacterIneligibility::MissingCharacterController);
    }
    const auto& transform = registry.get<Transform>(entity);
    const auto& controller = registry.get<CharacterController>(entity);
    if (!valid_physics_transform(transform)) {
        return std::unexpected(CharacterIneligibility::InvalidTransform);
    }
    if (!valid_character_controller(controller)) {
        return std::unexpected(CharacterIneligibility::InvalidCharacterController);
    }
    return CharacterComponents{.transform = &transform, .controller = &controller};
}

std::string_view character_ineligibility_message(CharacterIneligibility reason) noexcept {
    switch (reason) {
    case CharacterIneligibility::MissingTransform:
        return "Not a character: the entity has no Transform.";
    case CharacterIneligibility::HasParent:
        return "Not a character: characters must be root entities (this one has a parent).";
    case CharacterIneligibility::MissingCharacterController:
        return "Not a character: the entity has no Character Controller.";
    case CharacterIneligibility::InvalidTransform:
        return "Not a character: the Transform position or rotation is not a valid number.";
    case CharacterIneligibility::InvalidCharacterController:
        return "Not a character: the Character Controller has an invalid value.";
    }
    return "Not a character.";
}

} // namespace aurore::world
