#include "aurore/animation/sampling.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <type_traits>

namespace aurore::animation {

namespace {

template <typename T> [[nodiscard]] T value_at(const Track<T>& track, float seconds) {
    constexpr bool kRotation = std::is_same_v<T, glm::quat>;
    const bool cubic = track.interpolation == Interpolation::CubicSpline;
    const auto key = [&](std::size_t i) { return track.values[cubic ? (i * 3) + 1 : i]; };

    const auto after = std::ranges::upper_bound(track.times, seconds);
    if (after == track.times.begin()) {
        return key(0);
    }
    const auto next = static_cast<std::size_t>(after - track.times.begin());
    const std::size_t last = next - 1;
    if (after == track.times.end() || track.interpolation == Interpolation::Step) {
        return key(last);
    }
    const float span = track.times[next] - track.times[last];
    const float t = (seconds - track.times[last]) / span;
    if (!cubic) {
        if constexpr (kRotation) {
            return glm::normalize(glm::slerp(key(last), key(next), t));
        } else {
            return glm::mix(key(last), key(next), t);
        }
    }
    // The spline of glTF 2.0, appendix C.
    const float t2 = t * t;
    const float t3 = t2 * t;
    const T value = (key(last) * ((2.0F * t3) - (3.0F * t2) + 1.0F)) +
                    (track.values[(last * 3) + 2] * (span * (t3 - (2.0F * t2) + t))) +
                    (key(next) * ((3.0F * t2) - (2.0F * t3))) +
                    (track.values[next * 3] * (span * (t3 - t2)));
    if constexpr (kRotation) {
        return glm::normalize(value);
    } else {
        return value;
    }
}

} // namespace

std::vector<JointTransform> sample(const Skeleton& skeleton, const Clip& clip, float seconds) {
    std::vector<JointTransform> pose;
    pose.reserve(skeleton.joints.size());
    std::ranges::transform(skeleton.joints, std::back_inserter(pose), &Joint::rest);
    for (const Track<core::Vec3>& track : clip.translations) {
        pose.at(track.joint).translation = value_at(track, seconds);
    }
    for (const Track<glm::quat>& track : clip.rotations) {
        pose.at(track.joint).rotation = value_at(track, seconds);
    }
    for (const Track<core::Vec3>& track : clip.scales) {
        pose.at(track.joint).scale = value_at(track, seconds);
    }
    return pose;
}

float loop_time(double seconds, float duration) noexcept {
    if (!std::isfinite(seconds) || !(duration > 0.0F)) {
        return 0.0F;
    }
    const double length = duration;
    double in_clip = std::fmod(seconds, length);
    if (in_clip < 0.0) {
        in_clip += length;
    }
    const auto time = static_cast<float>(in_clip);
    return time < duration ? time : 0.0F; // the rounding may reach the end
}

std::vector<core::Mat4> skin_matrices(const Skeleton& skeleton,
                                      std::span<const JointTransform> pose) {
    std::vector<core::Mat4> matrices = joint_matrices(skeleton, pose);
    for (std::size_t i = 0; i < matrices.size(); ++i) {
        matrices[i] *= skeleton.joints[i].inverse_bind;
    }
    return matrices;
}

} // namespace aurore::animation
