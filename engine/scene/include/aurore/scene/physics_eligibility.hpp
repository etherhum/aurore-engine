#pragma once

// Which entities become physics bodies (ADR-0013's rule, shared by ADR-0025): an entity with a
// Transform and no parent, a RigidBody and a Collider, all with valid values. This is the only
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

} // namespace aurore::scene
