#include <aurore/animation/locomotion.hpp>
#include <aurore/animation/sampling.hpp>
#include <aurore/assets/gltf_mesh_importer.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

using namespace aurore;
using namespace aurore::animation;
using Catch::Approx;

namespace {

constexpr float kTick = 1.0F / 60.0F;

const assets::ImportedModel& mannequin() {
    static const assets::ImportedModel model =
        assets::import_gltf_mesh(std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" /
                                 "Characters" / "Mannequin" / "UAL1_Standard.glb");
    return model;
}

const Clip& clip(std::string_view name) {
    return *std::ranges::find(mannequin().clips, name, &Clip::name);
}

LocomotionClips clips() {
    return {.idle = &clip("Idle_Loop"), .walk = &clip("Walk_Loop"), .run = &clip("Jog_Fwd_Loop")};
}

std::size_t joint(std::string_view name) {
    const std::vector<Joint>& joints = mannequin().skeleton.joints;
    return static_cast<std::size_t>(std::ranges::find(joints, name, &Joint::name) - joints.begin());
}

std::vector<core::Vec3> places(const LocomotionState& state) {
    const Skeleton& skeleton = mannequin().skeleton;
    std::vector<core::Vec3> positions;
    for (const core::Mat4& matrix :
         joint_matrices(skeleton, locomotion_pose(skeleton, clips(), state))) {
        positions.emplace_back(matrix[3]);
    }
    return positions;
}

float farthest(const std::vector<core::Vec3>& a, const std::vector<core::Vec3>& b) {
    float distance = 0.0F;
    for (std::size_t i = 0; i < a.size(); ++i) {
        distance = std::max(distance, glm::length(a[i] - b[i]));
    }
    return distance;
}

// How far a foot moves over the ground while its sole lies on it, the most of both feet over two
// seconds at `speed`. The sole lies when the ball is within 2 cm of its lowest moment and the tip
// of the toes as high as the ball: not while it rolls off, with the weight on the other foot.
float slide(float speed) {
    constexpr float kStep = kTick / 4.0F; // a running foot is down for a tenth of a second
    LocomotionState state;
    for (int tick = 0; tick < 60; ++tick) {
        state = advance(state, clips(), speed, kTick);
    }
    constexpr int kTicks = 480;
    std::vector<std::vector<core::Vec3>> poses;
    for (int tick = 0; tick < kTicks; ++tick) {
        state = advance(state, clips(), speed, kStep);
        poses.push_back(places(state));
    }
    float most = 0.0F;
    for (const auto& [ball_name, tip_name] :
         {std::pair{"ball_l", "ball_leaf_l"}, std::pair{"ball_r", "ball_leaf_r"}}) {
        const std::size_t ball = joint(ball_name);
        const std::size_t tip = joint(tip_name);
        float lowest = std::numeric_limits<float>::infinity();
        for (const auto& pose : poses) {
            lowest = std::min(lowest, pose[ball].y);
        }
        int on_ground = 0;
        float first = 0.0F;
        float last = 0.0F;
        bool lay = false;
        for (int tick = 0; tick < kTicks; ++tick) {
            const std::vector<core::Vec3>& pose = poses[static_cast<std::size_t>(tick)];
            const bool lies =
                pose[ball].y < lowest + 0.02F && std::abs(pose[ball].y - pose[tip].y) < 0.002F;
            if (lies) {
                const float place = pose[ball].z + (speed * kStep * static_cast<float>(tick));
                first = lay ? std::min(first, place) : place;
                last = lay ? std::max(last, place) : place;
                most = std::max(most, last - first);
                ++on_ground;
            }
            lay = lies;
        }
        CAPTURE(speed, ball_name);
        CHECK(on_ground > 24); // else nothing was measured
    }
    return most;
}

} // namespace

TEST_CASE("the speed of a clip is that of its foot on the ground", "[animation][content]") {
    CHECK(clip("Walk_Loop").gait.speed == Approx(0.98F).margin(0.02));
    CHECK(clip("Jog_Fwd_Loop").gait.speed == Approx(5.9F).margin(0.1));
    CHECK(clip("Sprint_Loop").gait.speed == Approx(9.0F).margin(0.2));
    for (const char* const name : {"Idle_Loop", "Punch_Jab", "Dance_Loop", "A_TPose"}) {
        CAPTURE(name);
        CHECK(clip(name).gait.speed == 0.0F);
    }
    // The left foot lands first in both.
    CHECK(clip("Walk_Loop").gait.landing == Approx(0.09F).margin(0.03));
    CHECK(clip("Jog_Fwd_Loop").gait.landing == Approx(0.04F).margin(0.03));
}

TEST_CASE("a skeleton that moves no vertex and a clip without time have no gait", "[animation]") {
    Skeleton skeleton;
    skeleton.joints.resize(1);
    CHECK(measure_gait(skeleton, Clip{.name = "a", .duration = 1.0F}).speed == 0.0F);
    skeleton.joints[0].vertices.add({0.0F, 0.0F, 0.0F});
    skeleton.joints[0].vertices.add({0.0F, 1.0F, 0.0F});
    CHECK(measure_gait(skeleton, Clip{.name = "a"}).speed == 0.0F);
}

TEST_CASE("a foot on the ground stays in place", "[animation][content]") {
    const float walk = clip("Walk_Loop").gait.speed;
    const float run = clip("Jog_Fwd_Loop").gait.speed;
    const float walking = slide(walk);
    const float running = slide(run);
    CAPTURE(walking, running);
    CHECK(walking < 0.02F);
    CHECK(running < 0.02F);
    for (const float part : {0.1F, 0.2F, 0.35F, 0.5F, 0.65F, 0.8F, 0.9F}) {
        const float between = slide(glm::mix(walk, run, part));
        CAPTURE(part, between);
        CHECK(between < 0.05F);
    }
}

TEST_CASE("the pose never jumps from rest to running and back", "[animation][content]") {
    const float run = clip("Jog_Fwd_Loop").gait.speed;
    const auto largest = [](const std::vector<float>& speeds, LocomotionState state) {
        std::vector<core::Vec3> last = places(state);
        float most = 0.0F;
        for (const float speed : speeds) {
            state = advance(state, clips(), speed, kTick);
            std::vector<core::Vec3> now = places(state);
            most = std::max(most, farthest(last, now));
            last = std::move(now);
        }
        return std::pair{most, state};
    };
    const auto [start, running] = largest(std::vector<float>(60, run), {});
    const auto [steady, still] = largest(std::vector<float>(120, run), running);
    const auto [stop, rest] = largest(std::vector<float>(60, 0.0F), still);
    // The speed changes at once here, which no acceleration makes worse.
    CAPTURE(start, steady, stop);
    CHECK(steady > 0.05F);
    CHECK(start < 1.5F * steady);
    CHECK(stop < 1.5F * steady);
    CHECK(rest.moving == 0.0F);
    CHECK(rest.cycle == 0.0F);
    // At half of the walk the steps are whole, and under that they fade.
    const float walk = clip("Walk_Loop").gait.speed;
    const auto [slow, slowly] = largest(std::vector<float>(60, 0.25F * walk), {});
    CHECK(slow < steady);
    CHECK(slowly.moving == Approx(0.5F));
}

TEST_CASE("the legs stop with the character and the idle goes on", "[animation][content]") {
    LocomotionState state;
    for (int tick = 0; tick < 60; ++tick) {
        state = advance(state, clips(), 3.0F, kTick);
    }
    CHECK(state.moving == 1.0F);
    const LocomotionState stopped = advance(state, clips(), 0.0F, kTick);
    CHECK(stopped.cycle == state.cycle);
    CHECK(stopped.moving < 1.0F);
    CHECK(stopped.idle > state.idle);
    // The same for a speed that is not a number.
    CHECK(advance(state, clips(), std::numeric_limits<float>::quiet_NaN(), kTick) == stopped);
}

TEST_CASE("a character without all clips moves with those it has", "[animation][content]") {
    const Clip* const idle = &clip("Idle_Loop");
    const Clip* const walk = &clip("Walk_Loop");
    const Clip* const run = &clip("Jog_Fwd_Loop");
    const Skeleton& skeleton = mannequin().skeleton;
    const auto at_run = [&](const LocomotionClips& played) {
        LocomotionState state;
        for (int tick = 0; tick < 30; ++tick) {
            state = advance(state, played, run->gait.speed, kTick);
        }
        CHECK(locomotion_pose(skeleton, played, state).size() == skeleton.joints.size());
        return state;
    };
    CHECK(at_run({.idle = idle, .walk = walk, .run = walk}).moving == 1.0F);
    CHECK(at_run({.idle = idle, .walk = idle, .run = run}).moving == 1.0F);
    CHECK(at_run({.walk = walk, .run = run}).moving == 1.0F);
    CHECK(at_run({.idle = idle, .walk = idle, .run = idle}).moving == 0.0F);
    CHECK(at_run({}).moving == 0.0F);
}

TEST_CASE("the display goes the short way between two ticks", "[animation]") {
    const LocomotionState from{.idle = 0.9F, .cycle = 0.95F, .moving = 1.0F, .running = 0.2F};
    const LocomotionState to{.idle = 0.1F, .cycle = 0.05F, .moving = 1.0F, .running = 0.4F};
    CHECK(blend(from, to, 0.0F).cycle == Approx(0.95F));
    CHECK(blend(from, to, 1.0F) == to);
    const LocomotionState middle = blend(from, to, 0.25F);
    CHECK(middle.idle == Approx(0.95F));
    CHECK(middle.cycle == Approx(0.975F));
    CHECK(middle.running == Approx(0.25F));
    // Steps that begin show the ones they begin with.
    const LocomotionState begun =
        blend({.idle = 0.5F}, {.idle = 0.5F, .cycle = 0.3F, .moving = 0.1F, .running = 1.0F}, 0.5F);
    CHECK(begun.cycle == Approx(0.3F));
    CHECK(begun.running == 1.0F);
    CHECK(begun.moving == Approx(0.05F));
}
