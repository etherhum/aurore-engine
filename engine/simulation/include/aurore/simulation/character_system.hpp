#pragma once

#include <aurore/core/math.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>

namespace aurore::ecs {
class Registry;
}

namespace aurore::simulation {

// In the air, the fraction of the gap between the character's horizontal velocity and the input's
// that closes each tick (ADR-0028 section 5: 0.3 of the ground rate, which closes it at once).
inline constexpr float kCharacterAirControl = 0.3F;

// The horizontal world direction of `move` (+x right, +y forward, length at most 1) for a
// reference yaw in radians about +Y: at yaw 0 forward is -Z and right is +X, and a positive yaw
// turns both counter-clockwise seen from above (right-handed). The result's length is move's.
[[nodiscard]] core::Vec3 planar_move_direction(input::Axis2 move,
                                               float reference_yaw_radians) noexcept;

// The movement rule of ADR-0028 section 5, for one tick: the velocity to give the character from
// its state after the previous tick and this tick's actions.
// - On the ground the horizontal velocity is the input direction times walk_speed (releasing
//   `move` stops at once) and the vertical one this tick's gravity, which keeps the contact.
// - `jump` on its pressed edge while on the ground replaces the vertical velocity with
//   sqrt(2 * g * jump_height); holding it does nothing more and it does nothing in the air.
// - Otherwise (in the air or on steep ground) gravity accumulates on the last vertical motion and
//   the horizontal velocity closes kCharacterAirControl of its gap to the input each tick; the
//   backend keeps a character from walking up steep ground, so it slides down.
// g is physics::kGravityMetersPerSecondSquared and the tick physics::kFixedTickSeconds.
[[nodiscard]] core::Vec3 character_velocity(const physics::CharacterState& previous,
                                            const input::ActionState& actions,
                                            const ecs::CharacterController& controller,
                                            float reference_yaw_radians) noexcept;

// The owner of the Play character (ADR-0028 sections 3 and 4): the entity-to-character mapping and
// the movement rules, for one single-threaded registry/backend pair (the same lifetime rules as
// PhysicsSync: reset or destroy it before either owner goes). Per tick, before_tick() sets the
// character's velocity from the tick's action snapshot, the caller runs exactly one backend tick
// (PhysicsSync::tick()) and after_tick() writes the feet back to the entity's Transform position
// (its rotation and scale are kept: facing is M31).
//
// One character: spawn() takes the first eligible entity (scene::classify_character) in ascending
// entity index order. Edits while it runs: a changed capsule (radius, height, slope, step)
// recreates it where the entity is (its velocity restarts from rest, so a jump in progress ends), a
// moved Transform teleports it, and an entity that is destroyed
// or loses its eligibility loses its character (one warning); no other entity becomes the character
// until the next spawn().
class CharacterSystem final {
public:
    CharacterSystem(ecs::Registry& registry, physics::PhysicsBackend& backend);
    ~CharacterSystem();

    CharacterSystem(const CharacterSystem&) = delete;
    CharacterSystem& operator=(const CharacterSystem&) = delete;
    CharacterSystem(CharacterSystem&&) = delete;
    CharacterSystem& operator=(CharacterSystem&&) = delete;

    // Replaces any current character with the registry's chosen one, created at its Transform
    // position. Logs one warning per other CharacterController entity (the ignored eligible ones
    // and the ineligible ones with their reason) and one if the chosen entity also has a RigidBody
    // or a Collider (it is not a body). A scene without one has no character and nothing logged.
    // A backend failure throws with no character left.
    void spawn();

    // The yaw `move` is relative to (planar_move_direction); zero until the caller sets it.
    void set_reference_yaw(float radians) noexcept {
        reference_yaw_ = radians;
    }
    [[nodiscard]] float reference_yaw() const noexcept {
        return reference_yaw_;
    }

    // Before the backend tick: applies edits, then sets the velocity from `tick_actions`.
    void before_tick(const input::ActionState& tick_actions);
    // After the backend tick: writes the character's feet to its entity's Transform position.
    void after_tick();

    // Destroys the character, if any.
    void reset();

    // The character's entity, or ecs::kNullEntity.
    [[nodiscard]] ecs::Entity character_entity() const noexcept {
        return entity_;
    }

private:
    void create(ecs::Entity entity, const ecs::Transform& transform,
                const ecs::CharacterController& controller);

    ecs::Registry& registry_;
    physics::PhysicsBackend& backend_;
    ecs::Entity entity_ = ecs::kNullEntity;
    physics::CharacterHandle character_{};
    ecs::CharacterController controller_{};
    core::Vec3 written_position_{0.0F, 0.0F, 0.0F};
    float reference_yaw_ = 0.0F;
};

} // namespace aurore::simulation
