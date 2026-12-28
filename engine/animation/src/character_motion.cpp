#include "aurore/animation/character_motion.hpp"

#include <algorithm>
#include <utility>

#include "aurore/animation/sampling.hpp"

namespace aurore::animation {

namespace {

// Where the steps go on after a landing: the foot has come down and is under the body.
constexpr float kLandedCycle = 0.1F;
// Above this weight of the steps a character moves, and does not stop to land.
constexpr float kMoves = 0.5F;

[[nodiscard]] float fade_seconds(Motion motion) noexcept {
    switch (motion) {
    case Motion::Jump:
    case Motion::Land:
        return 0.1F;
    case Motion::Fall:
        return 0.2F;
    case Motion::Ground:
        break;
    }
    return 0.15F;
}

[[nodiscard]] const Clip* clip_of(const CharacterClips& clips, Motion motion) noexcept {
    switch (motion) {
    case Motion::Jump:
        return clips.jump;
    case Motion::Fall:
        return clips.fall;
    case Motion::Land:
        return clips.land;
    case Motion::Ground:
        break;
    }
    return nullptr;
}

// Forgets the `number` oldest layers.
void drop(CharacterMotion& state, std::size_t number) {
    std::ranges::rotate(state.layers, state.layers.begin() + static_cast<std::ptrdiff_t>(number));
    state.count -= number;
    std::fill(state.layers.begin() + static_cast<std::ptrdiff_t>(state.count), state.layers.end(),
              MotionLayer{});
    state.layers.front().weight = 1.0F;
}

// Nothing happens for a motion without a clip.
void start(CharacterMotion& state, const CharacterClips& clips, Motion motion, float seconds) {
    const Clip* const clip = clip_of(clips, motion);
    if (motion != Motion::Ground && clip == nullptr) {
        return;
    }
    if (state.count == state.layers.size()) {
        drop(state, 1);
    }
    state.layers.at(state.count) = {
        .motion = motion,
        .time = motion == Motion::Jump ? clip->gait.take_off * clip->duration : 0.0F,
        .weight = std::min(seconds / fade_seconds(motion), 1.0F)};
    ++state.count;
}

[[nodiscard]] bool shows_ground(const CharacterMotion& state) noexcept {
    return std::ranges::any_of(
        state.layers.begin(), state.layers.begin() + static_cast<std::ptrdiff_t>(state.count),
        [](Motion motion) { return motion == Motion::Ground; }, &MotionLayer::motion);
}

} // namespace

CharacterMotion advance(const CharacterMotion& state, const CharacterClips& clips,
                        const BodyMotion& body, float seconds) {
    CharacterMotion next = state;
    next.ground = advance(state.ground, clips.ground, body.speed, seconds);
    std::size_t covered = 0;
    for (std::size_t i = 0; i < next.count; ++i) {
        MotionLayer& layer = next.layers.at(i);
        layer.time += seconds;
        layer.weight = std::min(layer.weight + (seconds / fade_seconds(layer.motion)), 1.0F);
        covered = layer.weight >= 1.0F ? i : covered;
    }
    drop(next, covered);

    const bool rises = body.rise > 0.0F;
    const bool on_ground = !body.in_air && !rises;
    next.air = on_ground ? 0.0F : state.air + seconds;
    next.leapt = rises || (state.leapt && !on_ground);

    const MotionLayer latest = next.layers.at(next.count - 1);
    const bool shows_air = latest.motion == Motion::Jump || latest.motion == Motion::Fall;
    if (rises && !state.leapt) {
        start(next, clips, clips.jump != clips.fall ? Motion::Jump : Motion::Fall, seconds);
    } else if (!on_ground) {
        const bool jumped = latest.motion == Motion::Jump &&
                            (clips.jump == nullptr || latest.time >= clips.jump->duration);
        if (jumped || (!shows_air && next.air > kFallAfterSeconds)) {
            start(next, clips, Motion::Fall, seconds);
        }
    } else if (shows_air) {
        if (!shows_ground(next) && next.ground.moving > 0.0F) {
            next.ground.cycle = kLandedCycle;
        }
        // After a fall that had just begun to show, the character has nothing to land from.
        const bool lands = latest.weight >= 1.0F && next.ground.moving < kMoves &&
                           clips.land != nullptr && clips.land != clips.fall;
        start(next, clips, lands ? Motion::Land : Motion::Ground, seconds);
    } else if (latest.motion == Motion::Land &&
               (next.ground.moving >= kMoves || clips.land == nullptr ||
                latest.time >= clips.land->duration - fade_seconds(Motion::Ground))) {
        start(next, clips, Motion::Ground, seconds);
    }
    return next;
}

std::vector<JointTransform> character_pose(const Skeleton& skeleton, const CharacterClips& clips,
                                           const CharacterMotion& state) {
    const auto pose_of = [&](const MotionLayer& layer) {
        const Clip* const clip = clip_of(clips, layer.motion);
        if (clip == nullptr) {
            return locomotion_pose(skeleton, clips.ground, state.ground);
        }
        return sample(skeleton, *clip,
                      layer.motion == Motion::Fall ? loop_time(layer.time, clip->duration)
                                                   : layer.time);
    };
    std::vector<JointTransform> pose = pose_of(state.layers.front());
    for (std::size_t i = 1; i < state.count; ++i) {
        const MotionLayer& layer = state.layers.at(i);
        pose = blend(std::move(pose), pose_of(layer), layer.weight);
    }
    return pose;
}

std::vector<JointTransform> character_pose(const Skeleton& skeleton, const CharacterClips& clips,
                                           const CharacterMotion& from, const CharacterMotion& to,
                                           float alpha) {
    std::vector<JointTransform> pose = character_pose(skeleton, clips, to);
    if (alpha >= 1.0F || from == to) {
        return pose;
    }
    return blend(character_pose(skeleton, clips, from), pose, std::max(alpha, 0.0F));
}

} // namespace aurore::animation
