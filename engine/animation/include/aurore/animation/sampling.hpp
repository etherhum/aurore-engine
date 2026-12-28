#pragma once

// engine/animation - the pose of a skeleton at one time of a clip (ADR-0057).

#include <aurore/animation/clip.hpp>
#include <aurore/animation/skeleton.hpp>

#include <span>
#include <vector>

namespace aurore::animation {

// The place of each joint at `seconds`, held at the first and the last key outside the clip.
[[nodiscard]] std::vector<JointTransform> sample(const Skeleton& skeleton, const Clip& clip,
                                                 float seconds);

// `seconds` brought into a clip that repeats: in [0, duration). 0 for a clip without a duration
// and for a time that is not finite.
[[nodiscard]] float loop_time(double seconds, float duration) noexcept;

// What moves a stored vertex, for each joint: its matrix in the pose times its inverse bind matrix.
// `pose` has one transform for each joint.
[[nodiscard]] std::vector<core::Mat4> skin_matrices(const Skeleton& skeleton,
                                                    std::span<const JointTransform> pose);

} // namespace aurore::animation
