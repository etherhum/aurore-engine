#include "aurore/animation/locomotion.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <optional>
#include <utility>

#include "aurore/animation/sampling.hpp"

namespace aurore::animation {

namespace {

// Moments of a clip at which its feet are looked at.
constexpr std::size_t kMoments = 64;
// A joint this near the lowest one is on the ground, as a part of the model's height.
constexpr float kGroundPart = 0.02F;
// Slower than this a clip stays on its feet (m/s).
constexpr float kLeastGait = 0.05F;
// Under this part of the walk's speed the steps fade into the idle, else they would be slow motion.
constexpr float kStillPart = 0.5F;

[[nodiscard]] float median(std::vector<float>& values) {
    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::ranges::nth_element(values, middle);
    return *middle;
}

[[nodiscard]] float wrapped(float part) noexcept {
    const float in_cycle = part - std::floor(part);
    return in_cycle < 1.0F ? in_cycle : 0.0F; // the rounding may reach the end
}

// Between two parts of a cycle, the short way round.
[[nodiscard]] float blend_part(float from, float to, float alpha) noexcept {
    const float ahead = wrapped(to - from + 0.5F) - 0.5F;
    return wrapped(from + (ahead * alpha));
}

[[nodiscard]] float toward(float value, float target, float step) noexcept {
    return value + std::clamp(target - value, -step, step);
}

[[nodiscard]] bool walks(const Clip* clip) noexcept {
    return clip != nullptr && clip->gait.speed > kLeastGait && clip->duration > 0.0F;
}

// The clips that take steps. With one of them alone it is both.
struct Steps {
    const Clip* walk;
    const Clip* run;
};
[[nodiscard]] std::optional<Steps> steps_of(const LocomotionClips& clips) noexcept {
    const Clip* const walk = walks(clips.walk) ? clips.walk : clips.run;
    if (!walks(walk)) {
        return std::nullopt;
    }
    const bool faster = walks(clips.run) && clips.run->gait.speed > walk->gait.speed;
    return Steps{.walk = walk, .run = faster ? clips.run : walk};
}

[[nodiscard]] float cycle_length(const Clip& clip) noexcept {
    return clip.gait.speed * clip.duration;
}

[[nodiscard]] std::vector<JointTransform> step_pose(const Skeleton& skeleton, const Clip& clip,
                                                    float cycle) {
    return sample(skeleton, clip, wrapped(cycle + clip.gait.landing) * clip.duration);
}

} // namespace

Gait measure_gait(const Skeleton& skeleton, const Clip& clip) {
    std::vector<std::size_t> joints;
    Box model;
    for (std::size_t i = 0; i < skeleton.joints.size(); ++i) {
        if (const Box& vertices = skeleton.joints[i].vertices; !vertices.empty()) {
            joints.push_back(i);
            model.add(vertices.min);
            model.add(vertices.max);
        }
    }
    if (joints.empty() || !(clip.duration > 0.0F)) {
        return {};
    }
    const float step_seconds = clip.duration / static_cast<float>(kMoments);
    std::vector<std::vector<core::Vec3>> places(kMoments); // of `joints`, at each moment
    float ground = std::numeric_limits<float>::infinity();
    for (std::size_t moment = 0; moment < kMoments; ++moment) {
        const std::vector<core::Mat4> moved = joint_matrices(
            skeleton, sample(skeleton, clip, static_cast<float>(moment) * step_seconds));
        std::ranges::transform(joints, std::back_inserter(places[moment]),
                               [&](std::size_t joint) { return core::Vec3(moved[joint][3]); });
        for (const core::Vec3& place : places[moment]) {
            ground = std::min(ground, place.y);
        }
    }
    const float reach = ground + (kGroundPart * (model.max.y - model.min.y));
    const auto down = [&](std::size_t moment, std::size_t joint) {
        return places[moment % kMoments][joint].y < reach;
    };
    std::vector<std::size_t> feet;
    for (std::size_t joint = 0; joint < joints.size(); ++joint) {
        std::size_t moments = 0;
        for (std::size_t moment = 0; moment < kMoments; ++moment) {
            moments += down(moment, joint) ? 1U : 0U;
        }
        if (moments > 0 && moments < kMoments) {
            feet.push_back(joint);
        }
    }
    std::vector<float> across;
    std::vector<float> along;
    for (std::size_t moment = 0; moment < kMoments && !feet.empty(); ++moment) {
        const std::size_t foot = *std::ranges::min_element(
            feet, {}, [&](std::size_t joint) { return places[moment][joint].y; });
        if (down(moment, foot) && down(moment + 1, foot)) {
            const core::Vec3 moved =
                (places[(moment + 1) % kMoments][foot] - places[moment][foot]) / step_seconds;
            across.push_back(moved.x);
            along.push_back(moved.z);
        }
    }
    if (across.empty()) {
        return {};
    }
    Gait gait{.speed = std::hypot(median(across), median(along))};
    std::size_t longest = 0;
    for (std::size_t moment = 0; moment < kMoments; ++moment) {
        if (!down(moment, feet.front()) || down(moment + kMoments - 1, feet.front())) {
            continue;
        }
        std::size_t moments = 1;
        while (down(moment + moments, feet.front())) {
            ++moments;
        }
        if (moments > longest) {
            longest = moments;
            gait.landing = static_cast<float>(moment) / static_cast<float>(kMoments);
        }
    }
    return gait;
}

LocomotionState advance(const LocomotionState& state, const LocomotionClips& clips, float speed,
                        float seconds) noexcept {
    LocomotionState next = state;
    if (clips.idle != nullptr && clips.idle->duration > 0.0F) {
        next.idle = wrapped(state.idle + (seconds / clips.idle->duration));
    }
    const std::optional<Steps> steps = steps_of(clips);
    const float moved = steps.has_value() && std::isfinite(speed) ? std::max(speed, 0.0F) : 0.0F;
    float moving = 0.0F;
    float running = 0.0F;
    if (steps.has_value()) {
        const float walk = steps->walk->gait.speed;
        const float run = steps->run->gait.speed;
        moving = std::min(moved / (kStillPart * walk), 1.0F);
        running = run > walk ? std::clamp((moved - walk) / (run - walk), 0.0F, 1.0F) : 0.0F;
        const float length =
            glm::mix(cycle_length(*steps->walk), cycle_length(*steps->run), running);
        next.cycle = wrapped(state.cycle + (moved * seconds / length));
    }
    const float step = seconds / kLocomotionFadeSeconds;
    next.moving = toward(state.moving, moving, step);
    // Nothing of the steps shows at rest: they start with a foot that lands, at the right speed.
    next.running = state.moving > 0.0F ? toward(state.running, running, step) : running;
    if (!(next.moving > 0.0F)) {
        next.cycle = 0.0F;
        next.running = 0.0F;
    }
    return next;
}

LocomotionState blend(const LocomotionState& from, const LocomotionState& to,
                      float alpha) noexcept {
    const float part = std::clamp(alpha, 0.0F, 1.0F);
    if (part >= 1.0F) {
        return to;
    }
    // Where the steps do not show, their place is the one they have in the other state.
    const LocomotionState& first = from.moving > 0.0F ? from : to;
    const LocomotionState& last = to.moving > 0.0F ? to : from;
    return {.idle = blend_part(from.idle, to.idle, part),
            .cycle = blend_part(first.cycle, last.cycle, part),
            .moving = glm::mix(from.moving, to.moving, part),
            .running = glm::mix(first.running, last.running, part)};
}

std::vector<JointTransform> blend(std::vector<JointTransform> from,
                                  const std::vector<JointTransform>& to, float weight) {
    for (std::size_t i = 0; i < from.size(); ++i) {
        from[i].translation = glm::mix(from[i].translation, to.at(i).translation, weight);
        from[i].rotation = glm::normalize(glm::slerp(from[i].rotation, to.at(i).rotation, weight));
        from[i].scale = glm::mix(from[i].scale, to.at(i).scale, weight);
    }
    return from;
}

std::vector<JointTransform> locomotion_pose(const Skeleton& skeleton, const LocomotionClips& clips,
                                            const LocomotionState& state) {
    const std::optional<Steps> steps = steps_of(clips);
    std::vector<JointTransform> pose;
    if (!steps.has_value() || state.moving < 1.0F) {
        if (clips.idle != nullptr) {
            pose = sample(skeleton, *clips.idle, state.idle * clips.idle->duration);
        } else {
            std::ranges::transform(skeleton.joints, std::back_inserter(pose), &Joint::rest);
        }
    }
    if (!steps.has_value() || !(state.moving > 0.0F)) {
        return pose;
    }
    std::vector<JointTransform> step = step_pose(skeleton, *steps->walk, state.cycle);
    if (state.running > 0.0F && steps->run != steps->walk) {
        step = blend(std::move(step), step_pose(skeleton, *steps->run, state.cycle), state.running);
    }
    return pose.empty() ? step : blend(std::move(pose), step, state.moving);
}

} // namespace aurore::animation
