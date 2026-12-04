#pragma once

// Which entities become physics bodies (ADR-0013's rule, shared by ADR-0025): an entity with a
// Transform and no parent, no CharacterController (ADR-0028), a RigidBody and a Collider, all with
// valid values. This is the only
// copy of the rule: the sample's PhysicsSync (and later the editor's Play mode) creates bodies
// from `classify_physics_body`, and the editor explains an entity that does not become one with
// `physics_ineligibility_message`. Pure logic over the registry; no ImGui, no physics backend.

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>

#include <cstdint>
#include <expected>
#include <string_view>

namespace aurore::scene {

// Why an entity is not a physics body. Checked in this order, so the first failing rule is the
// reason. An entity with neither a RigidBody nor a Collider is simply not a physics entity; callers
// decide whether to show anything for it.
enum class PhysicsIneligibility : std::uint8_t {
    MissingTransform,
    HasParent,
    // A character entity is never also a body (ADR-0028 section 4).
    HasCharacterController,
    MissingRigidBody,
    MissingCollider,
    InvalidTransform,
    InvalidRigidBody,
    InvalidCollider,
};

// The components of an eligible entity. Valid until the registry's component storage changes.
struct PhysicsComponents {
    const ecs::Transform* transform;
    const ecs::RigidBody* rigid_body;
    const ecs::Collider* collider;
};

// A finite position and a finite, nonzero rotation (the backend normalizes it).
[[nodiscard]] bool valid_physics_transform(const ecs::Transform& transform) noexcept;

// Finite friction >= 0, restitution in [0, 1], and for a dynamic body a finite mass > 0 (a static
// or kinematic body ignores its mass).
[[nodiscard]] bool valid_rigid_body(const ecs::RigidBody& rigid_body) noexcept;

// A finite centre and a shape with finite positive dimensions.
[[nodiscard]] bool valid_collider(const ecs::Collider& collider) noexcept;

[[nodiscard]] std::expected<PhysicsComponents, PhysicsIneligibility>
classify_physics_body(const ecs::Registry& registry, ecs::Entity entity);

// A fixed one-line explanation per reason, for display.
[[nodiscard]] std::string_view physics_ineligibility_message(PhysicsIneligibility reason) noexcept;

// Which entities can become the Play character (ADR-0028 section 4): an entity with a Transform and
// no parent and a CharacterController, all with valid values. Whether it is also the one character
// Play accepts is the character system's choice. Checked in this order.
enum class CharacterIneligibility : std::uint8_t {
    MissingTransform,
    HasParent,
    MissingCharacterController,
    InvalidTransform,
    InvalidCharacterController,
};

// The components of an eligible character entity. Valid until the registry's storage changes.
struct CharacterComponents {
    const ecs::Transform* transform;
    const ecs::CharacterController* controller;
};

// Finite values, radius > 0, height >= 2 * radius, walk_speed in [0, kMaxCharacterWalkSpeed],
// jump_height >= 0, max_slope_degrees in (0, 90) and step_height >= 0.
[[nodiscard]] bool valid_character_controller(const ecs::CharacterController& controller) noexcept;

[[nodiscard]] std::expected<CharacterComponents, CharacterIneligibility>
classify_character(const ecs::Registry& registry, ecs::Entity entity);

// A fixed one-line explanation per reason, for display.
[[nodiscard]] std::string_view
character_ineligibility_message(CharacterIneligibility reason) noexcept;

} // namespace aurore::scene
