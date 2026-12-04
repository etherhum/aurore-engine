#include <aurore/scene/hierarchy_components.hpp>
#include <aurore/scene/physics_eligibility.hpp>

#include <cmath>
#include <variant>

namespace aurore::scene {
namespace {

bool is_finite(const core::Vec3& value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool valid_shape(const physics::Shape& shape) noexcept {
    if (const auto* box = std::get_if<physics::BoxShape>(&shape)) {
        const auto& extents = box->half_extents;
        return is_finite(extents) && extents.x > 0.0F && extents.y > 0.0F && extents.z > 0.0F;
    }
    const float radius = std::get<physics::SphereShape>(shape).radius;
    return std::isfinite(radius) && radius > 0.0F;
}

} // namespace

bool valid_physics_transform(const ecs::Transform& transform) noexcept {
    // Component checks avoid float-norm underflow/overflow. The backend normalizes every finite
    // nonzero quaternion using double intermediates.
    const glm::quat& rotation = transform.rotation;
    return is_finite(transform.position) && std::isfinite(rotation.x) &&
           std::isfinite(rotation.y) && std::isfinite(rotation.z) && std::isfinite(rotation.w) &&
           (rotation.x != 0.0F || rotation.y != 0.0F || rotation.z != 0.0F || rotation.w != 0.0F);
}

bool valid_rigid_body(const ecs::RigidBody& rigid_body) noexcept {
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

bool valid_collider(const ecs::Collider& collider) noexcept {
    return is_finite(collider.center) && valid_shape(collider.shape);
}

std::expected<PhysicsComponents, PhysicsIneligibility>
classify_physics_body(const ecs::Registry& registry, ecs::Entity entity) {
    if (!registry.has<ecs::Transform>(entity)) {
        return std::unexpected(PhysicsIneligibility::MissingTransform);
    }
    if (registry.has<Parent>(entity) && registry.get<Parent>(entity).parent != ecs::kNullEntity) {
        return std::unexpected(PhysicsIneligibility::HasParent);
    }
    if (registry.has<ecs::CharacterController>(entity)) {
        return std::unexpected(PhysicsIneligibility::HasCharacterController);
    }
    if (!registry.has<ecs::RigidBody>(entity)) {
        return std::unexpected(PhysicsIneligibility::MissingRigidBody);
    }
    if (!registry.has<ecs::Collider>(entity)) {
        return std::unexpected(PhysicsIneligibility::MissingCollider);
    }
    const auto& transform = registry.get<ecs::Transform>(entity);
    const auto& rigid_body = registry.get<ecs::RigidBody>(entity);
    const auto& collider = registry.get<ecs::Collider>(entity);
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

bool valid_character_controller(const ecs::CharacterController& controller) noexcept {
    const auto finite = [](float value) noexcept { return std::isfinite(value); };
    return finite(controller.radius) && finite(controller.height) &&
           finite(controller.walk_speed) && finite(controller.jump_height) &&
           finite(controller.max_slope_degrees) && finite(controller.step_height) &&
           controller.radius > 0.0F && controller.height >= 2.0F * controller.radius &&
           controller.walk_speed >= 0.0F && controller.walk_speed <= ecs::kMaxCharacterWalkSpeed &&
           controller.jump_height >= 0.0F && controller.max_slope_degrees > 0.0F &&
           controller.max_slope_degrees < 90.0F && controller.step_height >= 0.0F;
}

std::expected<CharacterComponents, CharacterIneligibility>
classify_character(const ecs::Registry& registry, ecs::Entity entity) {
    if (!registry.has<ecs::Transform>(entity)) {
        return std::unexpected(CharacterIneligibility::MissingTransform);
    }
    if (registry.has<Parent>(entity) && registry.get<Parent>(entity).parent != ecs::kNullEntity) {
        return std::unexpected(CharacterIneligibility::HasParent);
    }
    if (!registry.has<ecs::CharacterController>(entity)) {
        return std::unexpected(CharacterIneligibility::MissingCharacterController);
    }
    const auto& transform = registry.get<ecs::Transform>(entity);
    const auto& controller = registry.get<ecs::CharacterController>(entity);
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

} // namespace aurore::scene
