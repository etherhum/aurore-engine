#pragma once

#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/world/components.hpp>

#include <glm/gtc/quaternion.hpp>
#include <optional>

namespace aurore::ecs {
class Registry;
}

namespace aurore::simulation {

// In the air, the part of a ground tick's change of horizontal velocity that one tick makes
// (ADR-0028 section 5: 0.3 of the ground rate).
inline constexpr float kCharacterAirControl = 0.3F;

// How fast the character's facing turns toward its move direction, in degrees per second
// (ADR-0031 section 4): 12 degrees per 1/60 s tick, a half-turn in 0.25 s.
inline constexpr float kCharacterTurnRateDegreesPerSecond = 720.0F;

// The facing rule of ADR-0031 section 3, for one tick: `current` turned about +Y toward the
// horizontal `direction` by at most `max_step_radians`, along the shorter arc (a half-turn turns
// counter-clockwise seen from above), as a pure yaw whose front is local -Z (at yaw 0 the front is
// -Z, planar_move_direction's convention). The yaw of `current` is the one of its -Z axis projected
// on the ground (0 if it points straight up or down), so a tilt is dropped. A direction without a
// horizontal component (no move input) returns `current` unchanged.
[[nodiscard]] glm::quat character_facing(const glm::quat& current, core::Vec3 direction,
                                         float max_step_radians) noexcept;

// The horizontal world direction of `move` (+x right, +y forward, length at most 1) for a
// reference yaw in radians about +Y: at yaw 0 forward is -Z and right is +X, and a positive yaw
// turns both counter-clockwise seen from above (right-handed). The result's length is move's.
[[nodiscard]] core::Vec3 planar_move_direction(input::Axis2 move,
                                               float reference_yaw_radians) noexcept;

// The movement rule of ADR-0028 section 5, for one tick: the velocity to give the character from
// its state after the previous tick and this tick's actions.
// - The input asks for its direction times walk_speed, or run_speed while `run` is held; a stick
//   that is not fully deflected asks for less (ADR-0057 Decision 6).
// - On the ground the horizontal velocity changes toward that by at most `acceleration` times the
//   tick, starting, turning and stopping alike, and at once with an acceleration of 0. The vertical
//   one is this tick's gravity, which keeps the contact.
// - `jump` on its pressed edge while on the ground replaces the vertical velocity with
//   sqrt(2 * g * jump_height); holding it does nothing more and it does nothing in the air.
// - Otherwise (in the air or on steep ground) gravity accumulates on the last vertical motion and
//   the horizontal velocity makes kCharacterAirControl of a ground tick's change; the
//   backend keeps a character from walking up steep ground, so it slides down.
// g is physics::kGravityMetersPerSecondSquared and the tick physics::kFixedTickSeconds.
[[nodiscard]] core::Vec3 character_velocity(const physics::CharacterState& previous,
                                            const input::ActionState& actions,
                                            const world::CharacterController& controller,
                                            float reference_yaw_radians) noexcept;

// The horizontal velocity that a walking character carries into the next tick: what it asked for in
// the last one, less what an obstacle took. The backend reports the motion made, which a slope or
// the edge of a step alone makes shorter than asked; accelerating from that would never reach the
// speed uphill. `requested` was asked for on the ground in the state `from` and led to `moved`.
[[nodiscard]] core::Vec3 kept_velocity(const core::Vec3& requested,
                                       const physics::CharacterState& from,
                                       const physics::CharacterState& moved) noexcept;

// The owner of the Play character (ADR-0028 sections 3 and 4): the entity-to-character mapping and
// the movement rules, for one single-threaded registry/backend pair (the same lifetime rules as
// PhysicsSync: reset or destroy it before either owner goes). Per tick, before_tick() sets the
// character's velocity from the tick's action snapshot, the caller runs exactly one backend tick
// (PhysicsSync::tick()) and after_tick() writes the feet back to the entity's Transform position,
// then turns its rotation toward the tick's move direction at kCharacterTurnRateDegreesPerSecond
// (character_facing; ADR-0031 section 3, amending ADR-0028 section 3). A tick without move input
// keeps the rotation, so the character keeps its facing at rest and in the air, and an authored
// rotation stays until the first input. The scale is never written.
//
// One character: spawn() takes the first eligible entity (world::classify_character) in ascending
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

    // Before the backend tick: applies edits, then sets the velocity from `tick_actions` and notes
    // its move direction for the facing.
    void before_tick(const input::ActionState& tick_actions);
    // After the backend tick: writes the character's feet to its entity's Transform position and
    // turns its rotation toward the noted move direction (unchanged without move input).
    void after_tick();

    // Destroys the character, if any.
    void reset();

    // Where the last tick left the character and how it moved, from the backend. At rest without a
    // character.
    [[nodiscard]] physics::CharacterState state() const;

    // The character's entity, or ecs::kNullEntity.
    [[nodiscard]] ecs::Entity character_entity() const noexcept {
        return entity_;
    }

private:
    void create(ecs::Entity entity, const world::Transform& transform,
                const world::CharacterController& controller);

    ecs::Registry& registry_;
    physics::PhysicsBackend& backend_;
    ecs::Entity entity_ = ecs::kNullEntity;
    physics::CharacterHandle character_{};
    world::CharacterController controller_{};
    core::Vec3 written_position_{0.0F, 0.0F, 0.0F};
    core::Vec3 move_direction_{0.0F, 0.0F, 0.0F};        // this tick's, for after_tick's facing
    core::Vec3 requested_{0.0F, 0.0F, 0.0F};             // the last tick's velocity
    std::optional<physics::CharacterState> walked_from_; // where it asked for it, on the ground
    float reference_yaw_ = 0.0F;
};

} // namespace aurore::simulation
