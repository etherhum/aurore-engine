#pragma once

#include <aurore/core/math.hpp>

#include <cstdint>

namespace aurore::physics {

// Opaque identifier of a character (ADR-0028), valid only in its creating backend until
// destruction. Zero is invalid. Characters are not bodies: a body handle never names one.
struct CharacterHandle {
    std::uint64_t value = 0;
};

// A player capsule moved by collide-and-slide, upright along +Y, in meters (ADR-0028 section 2).
// The capsule is private to the character; `physics::Shape` does not gain a capsule.
struct CharacterDesc {
    // The bottom of the capsule (the feet), in world meters (finite).
    core::Vec3 position{0.0F, 0.0F, 0.0F};
    // Finite and positive.
    float radius = 0.3F;
    // Total height, finite and at least twice the radius (equal makes a sphere).
    float height = 1.8F;
    // Steepest walkable ground, in degrees, finite in (0, 90).
    float max_slope_degrees = 45.0F;
    // Highest step climbed without jumping, in meters, finite and nonnegative (zero climbs
    // nothing). Stepping down keeps the floor over a drop of up to max(step_height, 0.1 m).
    float step_height = 0.3F;
    // Largest force the character applies to the dynamic bodies it walks into, in newtons,
    // finite and nonnegative.
    float push_strength = 100.0F;
};

enum class GroundState {
    // Standing on walkable ground.
    OnGround,
    // Touching ground steeper than the maximum slope: it cannot walk up it, and the caller's
    // gravity makes it slide down.
    OnSteepGround,
    // Nothing supports it.
    InAir,
};

struct CharacterState {
    // The feet, in world meters.
    core::Vec3 position{0.0F, 0.0F, 0.0F};
    // The motion of the last tick (displacement over the tick length), after collisions; its
    // vertical part lies between zero and the requested vertical velocity, so climbing a step or
    // keeping the floor never reports a vertical speed. Zero before the first tick and after
    // set_character_position.
    core::Vec3 velocity{0.0F, 0.0F, 0.0F};
    GroundState ground = GroundState::InAir;
    // The supporting surface's normal while OnGround or OnSteepGround, otherwise zero.
    core::Vec3 ground_normal{0.0F, 0.0F, 0.0F};
};

} // namespace aurore::physics
