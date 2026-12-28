#pragma once

// engine/animation - a character on the ground and in the air (ADR-0057 Decision 7).

#include <aurore/animation/clip.hpp>
#include <aurore/animation/locomotion.hpp>
#include <aurore/animation/skeleton.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace aurore::animation {

// As LocomotionClips. A landing without a clip of its own has that of the fall, and then goes
// straight to the ground.
struct CharacterClips {
    LocomotionClips ground{};
    const Clip* jump = nullptr;
    const Clip* fall = nullptr; // repeats
    const Clip* land = nullptr;
};

// What the body did in a tick.
struct BodyMotion {
    float speed = 0.0F; // m/s over the ground, in the model's space
    float rise = 0.0F;  // m/s upwards; only a jump makes it positive
    bool in_air = false;
};

enum class Motion : std::uint8_t { Ground, Jump, Fall, Land };

// A motion that fades in over those before it.
struct MotionLayer {
    Motion motion = Motion::Ground;
    float time = 0.0F; // s in its clip; the ground has times of its own
    float weight = 1.0F;
    friend bool operator==(const MotionLayer&, const MotionLayer&) = default;
};

// After one tick of the simulation. Never saved.
struct CharacterMotion {
    LocomotionState ground{};
    // The first `count`, the latest last. A change during a fade adds one, so that no pose jumps.
    std::array<MotionLayer, 4> layers{};
    std::size_t count = 1;
    float air = 0.0F;   // s since the body was on the ground
    bool leapt = false; // in the air by a jump that has been shown
    friend bool operator==(const CharacterMotion&, const CharacterMotion&) = default;

    [[nodiscard]] Motion latest() const {
        return layers.at(count - 1).motion;
    }
};

// Longer than this in the air without a jump, a character falls: steps and slopes take less.
inline constexpr float kFallAfterSeconds = 0.1F;

// The motion `seconds` later. A jump starts at the clip's take-off and goes over into the fall. A
// character that lands and stands plays the landing; one that moves goes on with its steps.
[[nodiscard]] CharacterMotion advance(const CharacterMotion& state, const CharacterClips& clips,
                                      const BodyMotion& body, float seconds);

[[nodiscard]] std::vector<JointTransform>
character_pose(const Skeleton& skeleton, const CharacterClips& clips, const CharacterMotion& state);

// The same between two ticks: `from` at alpha 0 and `to` at 1.
[[nodiscard]] std::vector<JointTransform> character_pose(const Skeleton& skeleton,
                                                         const CharacterClips& clips,
                                                         const CharacterMotion& from,
                                                         const CharacterMotion& to, float alpha);

} // namespace aurore::animation
