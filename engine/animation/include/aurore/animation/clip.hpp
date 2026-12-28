#pragma once

// engine/animation - a movement of a skeleton, as the file stores it (ADR-0057).

#include <aurore/core/math.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace aurore::animation {

enum class Interpolation : std::uint8_t {
    Step,
    Linear,
    CubicSpline, // Hermite; each key has a tangent on both sides
};

// One moved property of one joint. `times` are seconds, strictly ascending and never empty.
// `values` has one entry per time, or three for CubicSpline: the tangent before the key, the
// value and the tangent after it.
template <typename T> struct Track {
    std::uint32_t joint = 0;
    Interpolation interpolation = Interpolation::Linear;
    std::vector<float> times;
    std::vector<T> values;
};

// How a clip on the spot walks.
struct Gait {
    // m/s in the model's space: the median speed of the lowest joint while it is on the ground. At
    // that speed the foot stays in place. 0 when no foot is lifted and put down.
    float speed = 0.0F;
    // The part of the clip, in [0, 1), at which the first foot in the order of the joints lands.
    float landing = 0.0F;
    // The part of the clip at which a foot that stands at its start leaves its place, so that a
    // jump can begin after its crouch. 0 when none does.
    float take_off = 0.0F;
};

// A property without a track keeps its rest value.
struct Clip {
    std::string name;      // unique in its model and never empty
    float duration = 0.0F; // the last key of all tracks
    Gait gait{};           // measured at import
    std::vector<Track<core::Vec3>> translations{};
    std::vector<Track<glm::quat>> rotations{}; // the values are unit quaternions, tangents are not
    std::vector<Track<core::Vec3>> scales{};
};

} // namespace aurore::animation
