// 0033:T002 (ADR-0030 section 5, spec R7): the runtime-only display poses of Play. The tick clock's
// remainder fraction, the pose and camera blends, the record fed by a real physics backend (blends
// exact between two tick states, snaps on appearance and edits, static bodies untouched), the tick
// state bit-equal with and without the record, and the editor Play session's feed (alpha while
// running, 1 while paused and after Step, the blended camera, nothing left after Stop).
// Window-free and ImGui-free.

#include <aurore/ecs/registry.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/simulation/camera_system.hpp>
#include <aurore/simulation/display_poses.hpp>
#include <aurore/simulation/physics_sync.hpp>
#include <aurore/simulation/tick_clock.hpp>
#include <aurore/world/components.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <filesystem>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <numbers>
#include <optional>
#include <vector>

#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"

using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Registry;
using aurore::editor::PlaySession;
using aurore::editor::PlayStartStatus;
using aurore::editor::SelectionState;
using aurore::input::ActionState;
using aurore::physics::BoxShape;
using aurore::physics::MotionType;
using aurore::physics::PhysicsBackend;
using aurore::scene_io::Scene;
using aurore::simulation::blend_camera_pose;
using aurore::simulation::blend_pose;
using aurore::simulation::BodyPose;
using aurore::simulation::CameraPose;
using aurore::simulation::DisplayPoses;
using aurore::simulation::PhysicsSync;
using aurore::simulation::TickClock;
using aurore::world::Collider;
using aurore::world::RigidBody;
using aurore::world::Transform;

namespace {

constexpr float kTick = 1.0F / 60.0F;
constexpr float kDegrees = std::numbers::pi_v<float> / 180.0F;

Entity add_body(Registry& registry, Vec3 position, MotionType motion, Vec3 half_extents,
                glm::quat rotation = glm::quat{1.0F, 0.0F, 0.0F, 0.0F}) {
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity, Transform{.position = position, .rotation = rotation});
    registry.emplace<RigidBody>(entity, RigidBody{.motion_type = motion});
    registry.emplace<Collider>(entity, Collider{.shape = BoxShape{.half_extents = half_extents}});
    return entity;
}

// A floor, a static pillar and a tilted dynamic box dropped onto the floor so it falls and turns.
struct FallingBox {
    Registry registry;
    std::unique_ptr<PhysicsBackend> backend = PhysicsBackend::create();
    PhysicsSync sync{registry, *backend};
    Entity floor = kNullEntity;
    Entity pillar = kNullEntity;
    Entity box = kNullEntity;

    FallingBox() {
        floor = add_body(registry, {0.0F, -0.5F, 0.0F}, MotionType::Static, {10.0F, 0.5F, 10.0F});
        pillar = add_body(registry, {4.0F, 1.0F, 0.0F}, MotionType::Static, {0.5F, 1.0F, 0.5F});
        box = add_body(registry, {0.0F, 3.0F, 0.0F}, MotionType::Dynamic, {0.5F, 0.5F, 0.5F},
                       glm::angleAxis(30.0F * kDegrees, glm::normalize(Vec3{1.0F, 0.0F, 1.0F})));
        sync.reconcile();
    }
    FallingBox(const FallingBox&) = delete;
    FallingBox& operator=(const FallingBox&) = delete;
    FallingBox(FallingBox&&) = delete;
    FallingBox& operator=(FallingBox&&) = delete;
    ~FallingBox() {
        sync.reset();
    }

    Transform& transform(Entity entity) {
        return registry.get<Transform>(entity);
    }
    void tick(DisplayPoses* poses) {
        if (poses != nullptr) {
            poses->before_tick(registry, kNullEntity, nullptr);
        }
        sync.tick();
        if (poses != nullptr) {
            poses->after_tick(registry, kNullEntity, nullptr);
        }
    }
};

bool same_bits(const Transform& a, const Transform& b) {
    return a.position == b.position && a.rotation == b.rotation && a.scale == b.scale;
}

void no_prepare(Scene& /*scene*/) {}

} // namespace

TEST_CASE("The tick clock reports its remainder as a fraction of a tick", "[simulation][display]") {
    TickClock clock;
    CHECK(clock.remainder_fraction() == 0.0F);
    static_cast<void>(clock.advance(kTick * 0.5F, ActionState{}, [](const ActionState&) {}));
    CHECK(std::abs(clock.remainder_fraction() - 0.5F) < 1e-4F);
    // 0.5 + 1.25 ticks: one tick runs, a quarter remains.
    CHECK(clock.advance(kTick * 1.25F, ActionState{}, [](const ActionState&) {}) == 1);
    CHECK(std::abs(clock.remainder_fraction() - 0.75F) < 1e-4F);
    // A Step leaves the remainder alone; reset clears it.
    clock.run_one_tick(ActionState{}, [](const ActionState&) {});
    CHECK(std::abs(clock.remainder_fraction() - 0.75F) < 1e-4F);
    clock.reset();
    CHECK(clock.remainder_fraction() == 0.0F);
}

TEST_CASE("Pose blends are exact at the tick states and take the short arc",
          "[simulation][display]") {
    const BodyPose from{.position = {0.0F, 1.0F, 2.0F},
                        .rotation = glm::angleAxis(0.0F, Vec3{0.0F, 1.0F, 0.0F})};
    const BodyPose to{.position = {2.0F, 3.0F, -2.0F},
                      .rotation = glm::angleAxis(90.0F * kDegrees, Vec3{0.0F, 1.0F, 0.0F})};
    CHECK(blend_pose(from, to, 0.0F) == from);
    CHECK(blend_pose(from, to, -1.0F) == from);
    CHECK(blend_pose(from, to, 1.0F) == to);
    CHECK(blend_pose(from, to, 2.0F) == to);

    const BodyPose half = blend_pose(from, to, 0.5F);
    CHECK(half.position == Vec3{1.0F, 2.0F, 0.0F});
    CHECK(std::abs(glm::length(half.rotation) - 1.0F) < 1e-6F);
    // Halfway in angle: 45 degrees about +Y.
    CHECK(std::abs(glm::angle(half.rotation) - (45.0F * kDegrees)) < 1e-4F);

    // -q is the same rotation as q: the blend does not swing through the long way.
    const BodyPose flipped{.position = to.position, .rotation = -to.rotation};
    const BodyPose short_arc = blend_pose(from, flipped, 0.5F);
    CHECK(std::abs(glm::angle(short_arc.rotation) - (45.0F * kDegrees)) < 1e-4F);

    const CameraPose camera_from{
        .pivot = {0.0F, 1.0F, 0.0F}, .yaw = 0.0F, .pitch = 0.2F, .boom = 4.0F};
    const CameraPose camera_to{
        .pivot = {1.0F, 1.0F, -1.0F}, .yaw = 7.0F, .pitch = 0.4F, .boom = 2.0F};
    CHECK(blend_camera_pose(camera_from, camera_to, 0.0F) == camera_from);
    CHECK(blend_camera_pose(camera_from, camera_to, 1.0F) == camera_to);
    const CameraPose camera_half = blend_camera_pose(camera_from, camera_to, 0.5F);
    CHECK(camera_half.pivot == Vec3{0.5F, 1.0F, -0.5F});
    CHECK(camera_half.yaw == 3.5F); // unwrapped: no turn the other way round
    CHECK(std::abs(camera_half.pitch - 0.3F) < 1e-6F);
    CHECK(camera_half.boom == 3.0F);
}

TEST_CASE("Display poses blend a falling body between its last two ticks on the real backend",
          "[simulation][display][physics]") {
    FallingBox world;
    DisplayPoses poses;

    // The first tick: no previous state, so the box snaps to its tick state.
    world.tick(&poses);
    CHECK(poses.size() == 1); // only the dynamic box moves
    const Transform first = world.transform(world.box);
    CHECK(same_bits(poses.transform(world.box, first, 0.5F), first));

    world.tick(&poses);
    const Transform second = world.transform(world.box);
    REQUIRE(second.position != first.position); // it falls
    const BodyPose from{.position = first.position, .rotation = first.rotation};
    const BodyPose to{.position = second.position, .rotation = second.rotation};
    CHECK(same_bits(poses.transform(world.box, second, 0.0F), first));
    CHECK(same_bits(poses.transform(world.box, second, 1.0F), second));
    const Transform half = poses.transform(world.box, second, 0.5F);
    CHECK(half.position == blend_pose(from, to, 0.5F).position);
    CHECK(half.rotation == blend_pose(from, to, 0.5F).rotation);
    CHECK(half.scale == second.scale);
    CHECK(half.position.y < first.position.y);
    CHECK(half.position.y > second.position.y);
    // The record only reads: the live Transform is the tick state.
    CHECK(same_bits(world.transform(world.box), second));

    // Static bodies are not moved roots: always drawn as they are.
    const Transform pillar = world.transform(world.pillar);
    CHECK(same_bits(poses.transform(world.pillar, pillar, 0.5F), pillar));

    // An edit between ticks snaps: the edited Transform is drawn, then the next tick has no
    // previous state and still shows the live one.
    world.transform(world.box).position.x += 1.0F;
    const Transform edited = world.transform(world.box);
    CHECK(same_bits(poses.transform(world.box, edited, 0.5F), edited));
    world.tick(&poses);
    const Transform after_edit = world.transform(world.box);
    CHECK(same_bits(poses.transform(world.box, after_edit, 0.5F), after_edit));
    // From the next tick on it blends again.
    world.tick(&poses);
    const Transform resumed = world.transform(world.box);
    CHECK(same_bits(poses.transform(world.box, resumed, 0.0F), after_edit));

    poses.reset();
    CHECK(poses.size() == 0);
    CHECK(same_bits(poses.transform(world.box, resumed, 0.5F), resumed));
}

TEST_CASE("The tick state is bit-equal with and without the display poses",
          "[simulation][display][physics]") {
    FallingBox with_record;
    FallingBox without_record;
    DisplayPoses poses;
    for (int tick = 0; tick < 180; ++tick) {
        with_record.tick(&poses);
        without_record.tick(nullptr);
        static_cast<void>(
            poses.transform(with_record.box, with_record.transform(with_record.box), 0.37F));
        REQUIRE(same_bits(with_record.transform(with_record.box),
                          without_record.transform(without_record.box)));
    }
}

namespace {

std::filesystem::path course_path() {
    return std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes" /
           "character_course.json";
}

} // namespace

TEST_CASE("The Play session feeds the display poses for the character and the follow camera",
          "[editor][play][display]") {
    auto scene = std::make_unique<Scene>();
    REQUIRE(scene->load(course_path()));
    SelectionState selection;
    PlaySession session;
    CHECK(session.display_alpha() == 1.0F); // not playing
    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
    const Entity player = session.character_entity();
    REQUIRE(player != kNullEntity);
    REQUIRE(session.camera_system() != nullptr);
    REQUIRE(session.camera_system()->active());
    const auto live = [&] { return scene->registry().get<Transform>(player); };

    ActionState walk;
    walk.move = {.x = 0.0F, .y = 1.0F};
    walk.look = {.x = 30.0F, .y = 0.0F}; // turn while walking, so the camera's yaw moves
    // Settle on the floor, then one walking frame: its tick has a previous state.
    for (int i = 0; i < 30; ++i) {
        REQUIRE(session.advance(scene, selection, kTick).stepped);
    }
    REQUIRE(session.advance(scene, selection, kTick, walk).stepped);
    const Transform before = live();
    const CameraPose camera_before = session.camera_system()->pose();
    // A frame of 1.5 ticks: one tick runs, about half a tick remains.
    REQUIRE(session.advance(scene, selection, kTick * 1.5F, walk).stepped);
    const Transform after = live();
    const CameraPose camera_after = session.camera_system()->pose();
    REQUIRE(after.position != before.position);
    REQUIRE(camera_after.yaw != camera_before.yaw);

    const float alpha = session.display_alpha();
    CHECK(std::abs(alpha - 0.5F) < 1e-3F);
    const BodyPose expected =
        blend_pose({.position = before.position, .rotation = before.rotation},
                   {.position = after.position, .rotation = after.rotation}, alpha);
    const Transform shown = session.display_transform(player, after);
    CHECK(shown.position == expected.position);
    CHECK(shown.rotation == expected.rotation);
    const std::optional<aurore::core::Camera> view = session.display_follow_camera(16.0F / 9.0F);
    const std::optional<aurore::core::Camera> blended = session.camera_system()->view(
        16.0F / 9.0F, blend_camera_pose(camera_before, camera_after, alpha));
    REQUIRE(view.has_value());
    REQUIRE(blended.has_value());
    CHECK(view->position == blended->position);
    CHECK(view->target == blended->target);
    CHECK(view->position != session.follow_camera(16.0F / 9.0F)->position);
    // The simulation's own state is the tick state, untouched by the display.
    CHECK(same_bits(live(), after));

    // Paused, and right after a Step, the view shows the exact tick state.
    session.pause();
    CHECK(session.display_alpha() == 1.0F);
    CHECK(same_bits(session.display_transform(player, live()), live()));
    CHECK(session.display_follow_camera(1.0F)->position == session.follow_camera(1.0F)->position);
    REQUIRE(session.step_once(scene, selection, walk).stepped);
    CHECK(session.display_alpha() == 1.0F);
    CHECK(same_bits(session.display_transform(player, live()), live()));
    CHECK(session.display_follow_camera(1.0F)->position == session.follow_camera(1.0F)->position);

    // Resumed: a teleport edit snaps to the live Transform.
    session.resume();
    REQUIRE(session.advance(scene, selection, kTick * 1.5F, walk).stepped);
    scene->registry().get<Transform>(player).position.x += 2.0F;
    CHECK(same_bits(session.display_transform(player, live()), live()));

    REQUIRE(session.stop(scene, selection));
    CHECK(session.display_poses().size() == 0);
    CHECK(session.display_alpha() == 1.0F);
    CHECK_FALSE(session.display_follow_camera(1.0F).has_value());
}

TEST_CASE("The Play session's simulation time follows the displayed ticks, held by Pause and "
          "advanced one tick by Step",
          "[editor][play][display][wind]") {
    // 0038:T003a (ADR-0037 section 5): the editor animates the plants' wind on this clock in Play.
    constexpr double kTickSeconds = 1.0 / 60.0;
    auto scene = std::make_unique<Scene>();
    REQUIRE(scene->load(course_path()));
    SelectionState selection;
    PlaySession session;
    CHECK(session.simulation_seconds() == 0.0); // not playing
    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
    CHECK(session.simulation_seconds() == 0.0);
    for (int i = 0; i < 10; ++i) {
        REQUIRE(session.advance(scene, selection, kTick).stepped);
    }
    // Running: between the last two ticks, at the display blend.
    REQUIRE(session.advance(scene, selection, kTick * 1.5F).stepped);
    const double running = session.simulation_seconds();
    CHECK(running == Catch::Approx((10.0 + session.display_alpha()) * kTickSeconds));

    session.pause();
    const double paused = session.simulation_seconds();
    CHECK(paused == Catch::Approx(11.0 * kTickSeconds));
    // A paused frame does not advance it.
    static_cast<void>(session.advance(scene, selection, kTick * 3.0F));
    CHECK(session.simulation_seconds() == paused);
    // A Step advances exactly one tick.
    REQUIRE(session.step_once(scene, selection).stepped);
    CHECK(session.simulation_seconds() == Catch::Approx(paused + kTickSeconds));

    REQUIRE(session.stop(scene, selection));
    CHECK(session.simulation_seconds() == 0.0);
}