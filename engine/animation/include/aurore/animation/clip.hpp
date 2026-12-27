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

// A property without a track keeps its rest value.
struct Clip {
    std::string name;      // unique in its model and never empty
    float duration = 0.0F; // the last key of all tracks
    std::vector<Track<core::Vec3>> translations;
    std::vector<Track<glm::quat>> rotations; // the values are unit quaternions, tangents are not
    std::vector<Track<core::Vec3>> scales;
};

} // namespace aurore::animation
