#pragma once

// engine/animation - how a character on the ground idles, walks and runs (ADR-0057 Decision 7).

#include <aurore/animation/clip.hpp>
#include <aurore/animation/skeleton.hpp>

#include <vector>

namespace aurore::animation {

// How `clip` walks, for Clip::gait. A foot is a joint that moves vertices and is near the lowest of
// them for a part of the clip.
[[nodiscard]] Gait measure_gait(const Skeleton& skeleton, const Clip& clip);

// What a character plays, not owned. The roles that have no clip are filled by their fallback
// before (world::kAnimatorRoles). nullptr: at rest.
struct LocomotionClips {
    const Clip* idle = nullptr;
    const Clip* walk = nullptr;
    const Clip* run = nullptr;
};

// After one tick of the simulation. Never saved.
struct LocomotionState {
    float idle = 0.0F;    // the part of the idle that has played, in [0, 1)
    float cycle = 0.0F;   // the part of the walk and of the run: at 0 the same foot lands in both
    float moving = 0.0F;  // from the idle at 0 to the walk and the run at 1
    float running = 0.0F; // from the walk at 0 to the run at 1
    friend bool operator==(const LocomotionState&, const LocomotionState&) = default;
};

// The state `seconds` later for a character that moved at `speed`, in m/s of the model's space.
// The cycle advances by the distance over the length of a step, so that a wall stops the legs. The
// weights follow the speed, each by its whole range in kLocomotionFadeSeconds at most: the speed
// itself may change at once.
inline constexpr float kLocomotionFadeSeconds = 0.2F;
[[nodiscard]] LocomotionState advance(const LocomotionState& state, const LocomotionClips& clips,
                                      float speed, float seconds) noexcept;

// Between the states of two ticks: `from` at alpha 0 and `to` at 1.
[[nodiscard]] LocomotionState blend(const LocomotionState& from, const LocomotionState& to,
                                    float alpha) noexcept;

// Between two poses of one skeleton, joint by joint.
[[nodiscard]] std::vector<JointTransform>
blend(std::vector<JointTransform> from, const std::vector<JointTransform>& to, float weight);

[[nodiscard]] std::vector<JointTransform> locomotion_pose(const Skeleton& skeleton,
                                                          const LocomotionClips& clips,
                                                          const LocomotionState& state);

} // namespace aurore::animation
