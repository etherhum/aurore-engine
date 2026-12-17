#pragma once

// Collision authoring for the Inspector (ADR-0025 sections 5 and 7): the value limits, the
// mesh-bounds fit and the add/remove/shape/fit operations, each applied and recorded as one
// PhysicsEdit. ImGui-free so every rule is testable; the widgets live in inspector_panel.cpp.

#include <aurore/assets/asset_manager.hpp>
#include <aurore/assets/mesh_asset.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/world/components.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace aurore::editor {

class EditHistory;

// The widget limits of ADR-0025 section 7 (unmeasured initial constants). Every value the
// Inspector writes is inside them, so a saved scene never holds a value its loader rejects.
inline constexpr float kMinColliderSize = 0.001F; // half extent or radius, meters
inline constexpr float kMaxColliderSize = 1000.0F;
inline constexpr float kMaxColliderCenter = 10000.0F; // each axis, +- meters
inline constexpr float kMaxFriction = 10.0F;
inline constexpr float kMaxRestitution = 1.0F;
inline constexpr float kMinMass = 0.001F; // kilograms
inline constexpr float kMaxMass = 100000.0F;
// The size of a collider that has nothing to fit to (ADR-0025 section 5).
inline constexpr float kDefaultColliderSize = 0.5F;
// The character widget limits (ADR-0028 section 4; unmeasured initial constants, 0031:T002a).
// Every value inside them is valid (world::valid_character_controller) once clamp_character
// has raised the height to at least twice the radius.
inline constexpr float kMinCharacterRadius = 0.05F; // meters
inline constexpr float kMaxCharacterRadius = 5.0F;
inline constexpr float kMaxCharacterHeight = 20.0F; // total, meters (at least 2 * radius)
inline constexpr float kMaxCharacterJumpHeight = 10.0F;
inline constexpr float kMinCharacterSlopeDegrees = 1.0F;
inline constexpr float kMaxCharacterSlopeDegrees = 89.0F;
inline constexpr float kMaxCharacterStepHeight = 2.0F;

enum class ColliderShapeKind : std::uint8_t { Box, Sphere };

[[nodiscard]] ColliderShapeKind collider_shape_kind(const world::Collider& collider) noexcept;

// Brings the values inside the limits above. A non-finite value takes the component default
// (mass 1, friction 0.5, restitution 0) before clamping.
void clamp_rigid_body(world::RigidBody& rigid_body) noexcept;
// A non-finite centre axis becomes 0 and a non-finite dimension kDefaultColliderSize before
// clamping.
void clamp_collider(world::Collider& collider) noexcept;
// A non-finite value takes the component default before clamping; the walking speed is clamped
// to [0, world::kMaxCharacterWalkSpeed] and the height, after its own limits, is raised to twice
// the radius when it is below it (the radius wins, so dragging the radius up grows the height).
void clamp_character(world::CharacterController& controller) noexcept;

// The bounds of the sub-mesh the entity's MeshRenderer draws, in the mesh's local space; nullopt
// when the entity has no MeshRenderer, the asset is not loaded, the sub-mesh does not exist or
// its bounds are unmeasured or not finite.
[[nodiscard]] std::optional<assets::MeshBounds>
entity_mesh_bounds(const ecs::Registry& registry, const assets::AssetManager& asset_manager,
                   ecs::Entity entity);

// A collider of `kind` fitted to `bounds` scaled by `scale` (ADR-0025 section 5): the box takes
// the centre and half extents of the scaled bounds, the sphere the same centre and the largest
// half extent. Half extents use the absolute scale; the centre uses the signed scale, so it sits
// where the (possibly mirrored) mesh is drawn. Without usable bounds or with a non-finite scale
// the collider is centred at 0 with kDefaultColliderSize. The result is clamped to the limits.
[[nodiscard]] world::Collider fit_collider(const std::optional<assets::MeshBounds>& bounds,
                                           const core::Vec3& scale, ColliderShapeKind kind);

// `collider` with a shape of `kind`, keeping the centre: a box becomes a sphere whose radius is
// its largest half extent, a sphere a cube whose half extents are its radius. The same kind
// returns the collider unchanged.
[[nodiscard]] world::Collider with_shape_kind(const world::Collider& collider,
                                              ColliderShapeKind kind);

// The operations of the Inspector. Each applies its change and records exactly one PhysicsEdit;
// it returns false and records nothing when there is nothing to do (an invalid entity, the
// component already present or absent, the same shape, a fit without a MeshRenderer, a fit or
// motion type that changes no value).
bool add_rigid_body(ecs::Registry& registry, EditHistory& history, ecs::Entity entity);
// The new collider is fitted to the entity's mesh times its Transform scale when the entity has
// a MeshRenderer (fit_collider), and centred at 0 with kDefaultColliderSize otherwise.
bool add_collider(ecs::Registry& registry, const assets::AssetManager& asset_manager,
                  EditHistory& history, ecs::Entity entity, ColliderShapeKind kind);
bool remove_rigid_body(ecs::Registry& registry, EditHistory& history, ecs::Entity entity);
bool remove_collider(ecs::Registry& registry, EditHistory& history, ecs::Entity entity);
bool set_collider_shape(ecs::Registry& registry, EditHistory& history, ecs::Entity entity,
                        ColliderShapeKind kind);
bool set_motion_type(ecs::Registry& registry, EditHistory& history, ecs::Entity entity,
                     physics::MotionType motion_type);
// "Fit to Mesh": refits the existing collider (same shape) to the entity's mesh. Requires a
// Collider and a MeshRenderer; unusable bounds give the default collider, as on Add.
bool fit_collider_to_mesh(ecs::Registry& registry, const assets::AssetManager& asset_manager,
                          EditHistory& history, ecs::Entity entity);

// Add Component > Character Controller (ADR-0028 section 4): the component defaults; and its
// removal. Each records one PhysicsEdit, like the collider operations above.
bool add_character_controller(ecs::Registry& registry, EditHistory& history, ecs::Entity entity);
bool remove_character_controller(ecs::Registry& registry, EditHistory& history, ecs::Entity entity);

// Why the entity's character is not used by Play, for the Inspector: the eligibility reason
// (world::character_ineligibility_message), or, for an eligible entity, that Play uses another
// one (it takes the first eligible entity in ascending entity index order, as
// simulation::CharacterSystem::spawn does). nullopt for the character Play uses and for an
// entity without a CharacterController.
[[nodiscard]] std::optional<std::string> character_status_message(const ecs::Registry& registry,
                                                                  ecs::Entity entity);

// Why the entity does not become a physics body (world::physics_ineligibility_message), for the
// Inspector; nullopt for an eligible entity and for one with neither a RigidBody nor a Collider.
[[nodiscard]] std::optional<std::string_view> physics_status_message(const ecs::Registry& registry,
                                                                     ecs::Entity entity);

} // namespace aurore::editor
