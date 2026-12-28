#include <aurore/animation/character_motion.hpp>
#include <aurore/animation/sampling.hpp>
#include <aurore/assets/project.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "../editor/asset_import.hpp"
#include "../editor/character_animation.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/play_session.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

using namespace aurore;
using namespace aurore::editor;

namespace {

constexpr double kTick = 1.0 / 60.0;

// The committed character on a floor, 3 m in front of a wall.
struct Course {
    test::TempDir project{"aurore_character_animation_"};
    test::CountingDevice device;
    assets::AssetDatabase database;
    residency::ResidencyManager gpu{device, database, core::jobs::engine_pool()};
    SceneAssets assets{database, gpu};
    std::unique_ptr<scene_io::Scene> scene = std::make_unique<scene_io::Scene>();
    SelectionState selection;
    EditHistory history;
    PlaySession session;
    ecs::Entity player;
    world::Animator animator{.idle = "Idle_Loop",
                             .walk = "Walk_Loop",
                             .run = "Jog_Fwd_Loop",
                             .jump = "Jump_Start",
                             .fall = "Jump_Loop",
                             .land = "Jump_Land"};

    Course() {
        test::write_project(project.root, "Course");
        database.open_project(assets::load_project(project.root).value());
        const auto imported = import_model(assets, *scene, selection, history,
                                           std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) /
                                               "Assets/Characters/Mannequin/UAL1_Standard.glb");
        REQUIRE(imported.ok);
        player = imported.root;
        ecs::Registry& registry = scene->registry();
        registry.get<world::Transform>(player).position = {0.0F, 0.0F, 0.0F};
        registry.emplace<world::CharacterController>(
            player, world::CharacterController{
                        .walk_speed = 1.0F, .run_speed = 6.0F, .acceleration = 20.0F});
        registry.emplace<world::Animator>(player, world::Animator(animator));
        add_box({0.0F, -0.5F, 0.0F}, {50.0F, 0.5F, 50.0F});
        add_box({0.0F, 2.0F, -4.0F}, {50.0F, 2.0F, 1.0F});
        session.set_clip_source([this](const ecs::Registry& played, ecs::Entity entity) {
            return character_clips(played, assets, entity);
        });
    }
    void add_box(const core::Vec3& position, const core::Vec3& half) {
        ecs::Registry& registry = scene->registry();
        const ecs::Entity box = registry.create();
        registry.emplace<world::Transform>(box, world::Transform{.position = position});
        registry.emplace<world::RigidBody>(
            box, world::RigidBody{.motion_type = physics::MotionType::Static});
        registry.emplace<world::Collider>(
            box, world::Collider{.shape = physics::BoxShape{.half_extents = half}});
    }
    void play() {
        REQUIRE(session.play(scene, selection, [](scene_io::Scene&) {}).status ==
                PlayStartStatus::Started);
    }
    void advance(double seconds, const input::ActionState& actions = {}) {
        REQUIRE(session.advance(scene, selection, seconds, actions).error.empty());
    }
    [[nodiscard]] animation::CharacterMotion motion() const {
        return session.animations().of(session.character_entity()).current;
    }
    [[nodiscard]] animation::LocomotionState state() const {
        return motion().ground;
    }
    [[nodiscard]] std::vector<PosedModel> poses() const {
        return play_poses(scene->registry(), assets, session.animations(), session.display_alpha());
    }
};

const input::ActionState kRun{.move = {.x = 0.0F, .y = 1.0F}, .look = {}, .jump = {}, .run = true};

} // namespace

TEST_CASE("the character runs by its real speed and stops at a wall",
          "[editor][animation][content]") {
    Course course;
    course.play();
    // Before the first tick: the first frame of the idle, as outside Play.
    CHECK(course.state() == animation::LocomotionState{});
    REQUIRE(course.poses().size() == 1);
    CHECK(course.poses()[0].entity == course.session.character_entity());
    CHECK(course.poses()[0].joints.size() == 66);

    for (int tick = 0; tick < 25; ++tick) {
        course.advance(kTick, kRun);
    }
    const animation::LocomotionState running = course.state();
    CHECK(running.moving == 1.0F);
    CHECK(running.running > 0.9F);
    CHECK(running.cycle > 0.0F);

    // The key is still held, and the wall is reached within a second.
    for (int tick = 0; tick < 90; ++tick) {
        course.advance(kTick, kRun);
    }
    const animation::LocomotionState at_wall = course.state();
    CHECK(at_wall.moving == 0.0F);
    CHECK(at_wall.cycle == 0.0F);
    course.advance(kTick, kRun);
    CHECK(course.state().moving == 0.0F);
    CHECK(course.state().idle != at_wall.idle);
}

TEST_CASE("the character jumps, falls and lands in Play", "[editor][animation][content]") {
    using animation::Motion;
    Course course;
    course.play();
    const auto tick = [&](const input::ActionState& actions) {
        course.advance(kTick, actions);
        return course.motion().latest();
    };
    const input::ActionState jump{
        .move = {}, .look = {}, .jump = {.held = true, .pressed = true, .released = false}};
    for (int settle = 0; settle < 10; ++settle) {
        CHECK(tick({}) == Motion::Ground);
    }
    CHECK(tick(jump) == Motion::Jump); // at once
    std::vector<Motion> shown;
    for (int after = 0; after < 180; ++after) {
        if (const Motion now = tick({}); shown.empty() || shown.back() != now) {
            shown.push_back(now);
        }
    }
    CHECK(shown == std::vector{Motion::Jump, Motion::Land, Motion::Ground});
    CHECK(course.motion().count == 1);
}

TEST_CASE("two runs of the same input give the same poses", "[editor][animation][content]") {
    Course course;
    const auto run = [&] {
        course.play();
        std::vector<std::vector<core::Mat4>> poses;
        for (int frame = 0; frame < 60; ++frame) {
            // Frames that do not fall on the ticks.
            course.advance(0.011, frame < 40 ? kRun : input::ActionState{});
            poses.push_back(course.poses().at(0).joints);
        }
        REQUIRE(course.session.stop(course.scene, course.selection));
        return poses;
    };
    const auto first = run();
    CHECK(first.front() != first.back());
    CHECK(run() == first);
}

TEST_CASE("Pause and Step hold the exact tick, and Stop leaves the authored character",
          "[editor][animation][content]") {
    Course course;
    course.play();
    for (int frame = 0; frame < 40; ++frame) {
        course.advance(0.011, kRun);
    }
    course.session.pause();
    const animation::CharacterMotion paused = course.motion();
    // The picture is that of the tick, not one between two.
    const auto exact = [&] {
        const auto clips = *character_clips(course.scene->registry(), course.assets,
                                            course.session.character_entity());
        const animation::Skeleton& skeleton =
            *course.assets.find_animation(course.poses().at(0).mesh).skeleton;
        return course.poses().at(0).joints ==
               animation::skin_matrices(
                   skeleton, animation::character_pose(skeleton, clips, course.motion()));
    };
    CHECK(exact());
    course.advance(1.0, kRun);
    CHECK(course.motion() == paused);

    CHECK(course.session.step_once(course.scene, course.selection, kRun).stepped);
    CHECK(course.motion().ground.cycle != paused.ground.cycle);
    CHECK(exact());

    REQUIRE(course.session.stop(course.scene, course.selection));
    CHECK(course.scene->registry().get<world::Animator>(course.player) == course.animator);
    CHECK(course.scene->registry().get<world::Transform>(course.player).position ==
          core::Vec3{0.0F});
    CHECK(course.session.animations().of(course.player).current == animation::CharacterMotion{});
}

TEST_CASE("a role without a clip plays that of its fallback", "[editor][animation][content]") {
    Course course;
    ecs::Registry& registry = course.scene->registry();
    auto& animator = registry.get<world::Animator>(course.player);
    const auto names = [&] {
        const auto clips = character_clips(registry, course.assets, course.player);
        REQUIRE(clips.has_value());
        std::vector<std::string> found;
        for (const animation::Clip* const clip :
             {clips->ground.idle, clips->ground.walk, clips->ground.run}) {
            found.push_back(clip != nullptr ? clip->name : "");
        }
        return found;
    };
    CHECK(names() == std::vector<std::string>{"Idle_Loop", "Walk_Loop", "Jog_Fwd_Loop"});
    animator.run = "not in the file";
    CHECK(names() == std::vector<std::string>{"Idle_Loop", "Walk_Loop", "Walk_Loop"});
    animator.walk.clear();
    CHECK(names() == std::vector<std::string>{"Idle_Loop", "Idle_Loop", "Idle_Loop"});
    animator = {.run = "Jog_Fwd_Loop"};
    CHECK(names() == std::vector<std::string>{"", "", "Jog_Fwd_Loop"});
    animator = {};
    CHECK_FALSE(character_clips(registry, course.assets, course.player).has_value());
}
