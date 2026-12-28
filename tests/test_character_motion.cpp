#include <aurore/animation/character_motion.hpp>
#include <aurore/assets/gltf_mesh_importer.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <string_view>
#include <utility>
#include <vector>

using namespace aurore;
using namespace aurore::animation;
using Catch::Approx;

namespace {

constexpr float kTick = 1.0F / 60.0F;
constexpr float kGravity = 9.81F;

const assets::ImportedModel& mannequin() {
    static const assets::ImportedModel model =
        assets::import_gltf_mesh(std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" /
                                 "Characters" / "Mannequin" / "UAL1_Standard.glb");
    return model;
}

const Clip& clip(std::string_view name) {
    return *std::ranges::find(mannequin().clips, name, &Clip::name);
}

CharacterClips all_clips() {
    return {.ground = {.idle = &clip("Idle_Loop"),
                       .walk = &clip("Walk_Loop"),
                       .run = &clip("Jog_Fwd_Loop")},
            .jump = &clip("Jump_Start"),
            .fall = &clip("Jump_Loop"),
            .land = &clip("Jump_Land")};
}

// A character over a flat floor, with the poses that it shows.
struct Walker {
    CharacterClips clips = all_clips();
    CharacterMotion motion{};
    float speed = 0.0F;
    float height = 0.0F;
    float rise = 0.0F;
    float largest = 0.0F; // the farthest that a joint moved in a tick, in the model's space
    float lowest_pelvis = 10.0F;
    std::vector<Motion> shown{Motion::Ground};
    std::vector<core::Vec3> places = joints();

    std::vector<core::Vec3> joints() const {
        std::vector<core::Vec3> found;
        const Skeleton& skeleton = mannequin().skeleton;
        for (const core::Mat4& matrix :
             joint_matrices(skeleton, character_pose(skeleton, clips, motion))) {
            found.emplace_back(matrix[3]);
        }
        return found;
    }
    void tick(bool jump = false) {
        const bool on_ground = height <= 0.0F;
        rise = on_ground ? (jump ? std::sqrt(2.0F * kGravity) : 0.0F) : rise - (kGravity * kTick);
        const float before = height;
        height = std::max(height + (rise * kTick), 0.0F);
        motion = advance(
            motion, clips,
            {.speed = speed, .rise = (height - before) / kTick, .in_air = height > 0.0F}, kTick);
        if (shown.back() != motion.latest()) {
            shown.push_back(motion.latest());
        }
        const std::vector<core::Vec3> now = joints();
        for (std::size_t i = 0; i < now.size(); ++i) {
            largest = std::max(largest, glm::length(now[i] - places[i]));
        }
        places = now;
        const auto pelvis = std::ranges::find(mannequin().skeleton.joints, "pelvis", &Joint::name);
        lowest_pelvis = std::min(
            lowest_pelvis,
            places[static_cast<std::size_t>(pelvis - mannequin().skeleton.joints.begin())].y);
    }
    void run(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            tick();
        }
    }
    void until_landed() {
        for (int i = 0; i < 600 && height > 0.0F; ++i) {
            tick();
        }
    }
    void forget() {
        largest = 0.0F;
        lowest_pelvis = 10.0F;
        shown = {motion.latest()};
    }
};

// More than any tick of the run at its own speed (0.18 m) by half: nothing jumps.
constexpr float kNoJump = 0.27F;

} // namespace

TEST_CASE("the take-off of a clip is after its crouch", "[animation][content]") {
    const Clip& jump = clip("Jump_Start");
    const float seconds = jump.gait.take_off * jump.duration;
    CHECK(seconds > 0.08F); // the body is upright from here
    CHECK(seconds < 0.15F);
    CHECK(clip("Idle_Loop").gait.take_off == 0.0F);
    CHECK(clip("Jump_Land").gait.take_off == 0.0F);
}

TEST_CASE("a jump at rest leaves the ground without a crouch and lands", "[animation][content]") {
    Walker walker;
    walker.run(30);
    const float standing = walker.lowest_pelvis;
    walker.forget();
    walker.tick(true);
    CHECK(walker.motion.latest() == Motion::Jump);
    walker.until_landed();
    CHECK(walker.lowest_pelvis > standing - 0.05F);
    walker.run(100);
    CHECK(walker.shown == std::vector{Motion::Ground, Motion::Jump, Motion::Land, Motion::Ground});
    CHECK(walker.motion.count == 1);
    CHECK(walker.lowest_pelvis < standing - 0.2F); // the knees take the landing
    CAPTURE(walker.largest);
    CHECK(walker.largest < kNoJump);
}

TEST_CASE("a character that runs lands on its steps", "[animation][content]") {
    Walker walker;
    walker.speed = clip("Jog_Fwd_Loop").gait.speed;
    walker.run(60);
    walker.forget();
    walker.tick(true);
    walker.until_landed();
    walker.run(30);
    CHECK(walker.shown == std::vector{Motion::Ground, Motion::Jump, Motion::Ground});
    CAPTURE(walker.largest);
    CHECK(walker.largest < kNoJump);
    // One that stops in the air lands, and one that sets off from the landing leaves it.
    walker.tick(true);
    walker.speed = 0.0F;
    walker.until_landed();
    CHECK(walker.motion.latest() == Motion::Land);
    walker.speed = clip("Walk_Loop").gait.speed;
    walker.run(15);
    CHECK(walker.motion.latest() == Motion::Ground);
    CHECK(walker.largest < kNoJump);
}

TEST_CASE("a fall begins after a moment in the air and repeats", "[animation][content]") {
    Walker walker;
    walker.run(10);
    // A step down of 0.04 m: no fall.
    walker.height = 0.04F;
    walker.until_landed();
    CHECK(walker.motion.latest() == Motion::Ground);
    CHECK(walker.shown.size() == 1);

    walker.height = 60.0F;
    walker.run(6);
    CHECK(walker.motion.latest() == Motion::Ground);
    walker.run(2);
    CHECK(walker.motion.latest() == Motion::Fall);
    walker.run(180); // longer than the clip
    CHECK(walker.motion.count == 1);
    CHECK(walker.motion.layers[0].time > clip("Jump_Loop").duration);
    CHECK(walker.largest < 0.1F);
    walker.until_landed();
    CHECK(walker.motion.latest() == Motion::Land);

    // A long jump goes over into the fall.
    walker.run(120);
    walker.forget();
    walker.tick(true);
    walker.height = 40.0F;
    walker.run(100);
    CHECK(walker.shown == std::vector{Motion::Ground, Motion::Jump, Motion::Fall});
    CHECK(walker.largest < kNoJump);
}

TEST_CASE("a second jump works at once, at every moment of the landing", "[animation][content]") {
    for (const float speed : {0.0F, clip("Jog_Fwd_Loop").gait.speed}) {
        for (int wait = 0; wait < 14; ++wait) {
            CAPTURE(speed, wait);
            Walker walker;
            walker.speed = speed;
            walker.run(30);
            walker.tick(true);
            walker.until_landed();
            walker.run(wait);
            walker.tick(true);
            CHECK(walker.motion.latest() == Motion::Jump);
            CHECK(walker.motion.layers.at(walker.motion.count - 1).time ==
                  Approx(clip("Jump_Start").gait.take_off * clip("Jump_Start").duration));
            walker.until_landed();
            CHECK(walker.largest < kNoJump);
        }
    }
}

TEST_CASE("a character without the clips of the air stays on its steps", "[animation][content]") {
    Walker walker;
    walker.clips.jump = nullptr;
    walker.clips.fall = nullptr;
    walker.clips.land = nullptr;
    walker.tick(true);
    walker.until_landed();
    CHECK(walker.shown == std::vector{Motion::Ground});

    // The fallbacks: the fall alone is the jump too, and there is no landing.
    walker.clips.fall = &clip("Jump_Loop");
    walker.clips.jump = walker.clips.fall;
    walker.clips.land = walker.clips.fall;
    walker.tick(true);
    CHECK(walker.motion.latest() == Motion::Fall);
    walker.until_landed();
    CHECK(walker.motion.latest() == Motion::Ground);

    // A clip that goes away during its motion, as the Inspector allows.
    walker.clips = all_clips();
    walker.run(30);
    walker.tick(true);
    walker.clips.jump = nullptr;
    walker.tick();
    CHECK(walker.motion.latest() == Motion::Fall);
}
