// 0031:T003 (ADR-0028 section 7): the committed character course in the Sandbox project,
// `projects/Sandbox/Assets/Scenes/character_course.json`, played through the editor's Play session
// on the real physics backend. The course is built with the editor's boxes (the built-in unit cube
// scaled to the box, a static box collider of the same size, a Sandbox material) and one character.
// 0032:T003 (ADR-0029 section 6) added the follow camera, a low-ceiling tunnel and a pillar; the
// M28 elements are unchanged.
//
// The hidden case "[.][course-generate]" writes the file from build_course() below; run it only to
// change the course on purpose:
//   build\msvc-debug\tests\aurore_cpu_tests.exe "[course-generate]"
// The other cases load the committed file, so they test what the editor opens.

#include <aurore/animation/character_motion.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/simulation/camera_system.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/camera_eligibility.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/physics_eligibility.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <glm/gtc/quaternion.hpp>
#include <iterator>
#include <memory>
#include <numbers>
#include <optional>
#include <string>

#include "../editor/builtin_assets.hpp"
#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"
#include "sandbox_character.hpp"
#include "sandbox_entity.hpp"

using aurore::core::AssetId;
using aurore::core::Vec3;
using Quat = glm::quat;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Name;
using aurore::ecs::Registry;
using aurore::editor::PlaySession;
using aurore::editor::PlayStartStatus;
using aurore::editor::SelectionState;
using aurore::input::ActionState;
using aurore::physics::BoxShape;
using aurore::physics::MotionType;
using aurore::scene_io::Scene;
using aurore::world::CharacterController;
using aurore::world::Collider;
using aurore::world::Light;
using aurore::world::LightType;
using aurore::world::MaterialRef;
using aurore::world::MeshRenderer;
using aurore::world::RigidBody;
using aurore::world::Transform;

namespace {

constexpr float kTick = 1.0F / 60.0F;
constexpr float kDegrees = std::numbers::pi_v<float> / 180.0F;

// The Sandbox materials (their .meta.json ids).
const AssetId kWoodFloor = AssetId::from_string("ac47e271-1b7f-4ae1-8965-7b06bab79107");
const AssetId kRock = AssetId::from_string("fe3aaa9f-a6b6-4401-9be9-32906b1d41f6");
const AssetId kSteel = AssetId::from_string("3f87ed29-5970-4e9e-a866-3a89722eed49");

// The layout, in meters. The floor's top is y = 0 from z = +4 to the ledge at z = -12, and the
// lower floor's top is y = -1.5 beyond it. The player starts at the origin side facing -Z (the
// editor's default view), with lanes along -Z: the corner walls on the left, the two steps either
// side of the middle lane to the ledge, and the two slopes on the right.
constexpr Vec3 kPlayerStart{0.0F, 0.0F, 2.0F};
constexpr float kLedgeZ = -12.0F;
constexpr float kLowerFloorTop = -1.5F;
constexpr float kLowStepX = -1.5F; // 0.2 m step, z in [-5, -3]
constexpr float kHighStepX = 1.5F; // 0.5 m step, z in [-5, -3]
constexpr float kStepNearZ = -3.0F;
constexpr float kLowStepHeight = 0.2F;
constexpr float kHighStepHeight = 0.5F;
constexpr float kSideWallX = -6.0F; // its inner face at x = -5.75, z in [-8, 0]
constexpr float kBackWallZ = -8.0F; // its near face at z = -7.75, x in [-6, -2]
constexpr float kWallHalfThickness = 0.25F;
constexpr float kGentleSlopeX =
    4.5F; // 30 degrees, 4 m long, 1 m to 2 m above the floor at its far end
constexpr float kSteepSlopeX = 7.5F; // 55 degrees, 3 m long
constexpr float kSlopeNearZ = -2.0F;
constexpr float kGentleSlopeDegrees = 30.0F;
constexpr float kSteepSlopeDegrees = 55.0F;
constexpr Vec3 kCrateStart{3.0F, 0.25F, 1.5F};
// The tunnel, left of the side wall: open at both ends along Z (z in [-6, 0]), inside x in
// [-9.5, -7.5], its ceiling's underside 2.2 m above the floor (the 1.8 m character fits, the
// default follow camera does not).
constexpr float kTunnelX = -8.5F;
constexpr float kTunnelNearZ = 0.0F;
constexpr float kTunnelFarZ = -6.0F;
constexpr float kTunnelCeiling = 2.2F;
// A 3 m pillar, 0.6 m square, between the start and the back wall.
constexpr Vec3 kPillarCenter{-3.0F, 1.5F, -2.0F};
constexpr Vec3 kPillarHalfExtents{0.3F, 1.5F, 0.3F};

void make_box(Registry& registry, Entity entity, const char* name, Vec3 center, Vec3 half_extents,
              AssetId material, Quat rotation, RigidBody body) {
    registry.emplace<Transform>(
        entity, Transform{.position = center, .rotation = rotation, .scale = half_extents * 2.0F});
    registry.emplace<Name>(entity, Name{.value = name});
    registry.emplace<MeshRenderer>(entity, MeshRenderer{.mesh = aurore::editor::builtin_cube_id()});
    registry.emplace<MaterialRef>(entity, MaterialRef{.material = material});
    registry.emplace<RigidBody>(entity, body);
    registry.emplace<Collider>(entity, Collider{.shape = BoxShape{.half_extents = half_extents}});
}

Entity add_box(Scene& scene, const char* name, Vec3 center, Vec3 half_extents, AssetId material,
               Quat rotation = Quat{1.0F, 0.0F, 0.0F, 0.0F},
               RigidBody body = RigidBody{.motion_type = MotionType::Static}) {
    Registry& registry = scene.registry();
    const Entity entity =
        aurore::test::add_sandbox_entity(registry, aurore::test::SandboxFamily::Course);
    make_box(registry, entity, name, center, half_extents, material, rotation, body);
    return entity;
}

// A slab tilted up toward -Z by `degrees` whose top surface starts at floor level at z = near_z:
// the slab's top near edge is the line (y = 0, z = near_z).
void add_slope(Scene& scene, const char* name, float x, float near_z, float degrees,
               float half_length) {
    constexpr float kHalfThickness = 0.25F;
    const float angle = degrees * kDegrees;
    const float sine = std::sin(angle);
    const float cosine = std::cos(angle);
    // Rotating about +X by `angle` maps the local top near edge (0, t, L) to
    // (0, t cos - L sin, t sin + L cos) from the centre.
    const Vec3 center{x, (half_length * sine) - (kHalfThickness * cosine),
                      near_z - (kHalfThickness * sine) - (half_length * cosine)};
    static_cast<void>(add_box(scene, name, center, {1.0F, kHalfThickness, half_length}, kRock,
                              glm::angleAxis(angle, Vec3{1.0F, 0.0F, 0.0F})));
}

void build_course(Scene& scene) {
    // Floors: the upper one ends at the ledge, the lower one continues 1.5 m below.
    static_cast<void>(
        add_box(scene, "Floor", {0.0F, -0.25F, -4.0F}, {10.0F, 0.25F, 8.0F}, kWoodFloor));
    static_cast<void>(add_box(scene, "Lower Floor", {0.0F, kLowerFloorTop - 0.25F, -18.0F},
                              {10.0F, 0.25F, 6.0F}, kWoodFloor));

    // A wall and a corner.
    static_cast<void>(add_box(scene, "Side Wall", {kSideWallX, 1.0F, -4.0F},
                              {kWallHalfThickness, 1.0F, 4.0F}, kSteel));
    static_cast<void>(add_box(scene, "Back Wall", {-4.0F, 1.0F, kBackWallZ},
                              {2.0F, 1.0F, kWallHalfThickness}, kSteel));

    // Steps: under and over the default 0.3 m step height.
    static_cast<void>(add_box(scene, "Step 0.2 m",
                              {kLowStepX, kLowStepHeight / 2.0F, kStepNearZ - 1.0F},
                              {0.75F, kLowStepHeight / 2.0F, 1.0F}, kRock));
    static_cast<void>(add_box(scene, "Step 0.5 m",
                              {kHighStepX, kHighStepHeight / 2.0F, kStepNearZ - 1.0F},
                              {0.75F, kHighStepHeight / 2.0F, 1.0F}, kRock));

    // Slopes: under and over the default 45 degree limit; a platform at the gentle one's top.
    add_slope(scene, "Slope 30 deg", kGentleSlopeX, kSlopeNearZ, kGentleSlopeDegrees, 2.0F);
    const float gentle_far_z =
        kSlopeNearZ - (4.0F * std::cos(kGentleSlopeDegrees * kDegrees));      // about -5.46
    const float gentle_top = 4.0F * std::sin(kGentleSlopeDegrees * kDegrees); // 2 m
    static_cast<void>(add_box(scene, "Slope Platform",
                              {kGentleSlopeX, gentle_top / 2.0F, gentle_far_z - 1.0F},
                              {1.0F, gentle_top / 2.0F, 1.0F}, kRock));
    add_slope(scene, "Slope 55 deg", kSteepSlopeX, kSlopeNearZ, kSteepSlopeDegrees, 1.5F);

    // A light dynamic crate the character can push (5 kg, under push_strength / g).
    static_cast<void>(add_box(
        scene, "Crate", kCrateStart, {0.25F, 0.25F, 0.25F}, kSteel, Quat{1.0F, 0.0F, 0.0F, 0.0F},
        RigidBody{.motion_type = MotionType::Dynamic, .mass = 5.0F, .friction = 0.5F}));

    // The sun (the editor's default directional light).
    Registry& registry = scene.registry();
    const Entity sun =
        aurore::test::add_sandbox_entity(registry, aurore::test::SandboxFamily::Course);
    registry.emplace<Transform>(
        sun, Transform{.position = {-1.5F, 4.0F, 1.0F},
                       .rotation = glm::quatLookAt(glm::normalize(Vec3{-0.3F, -0.8F, -0.4F}),
                                                   Vec3{0.0F, 1.0F, 0.0F})});
    registry.emplace<Name>(sun, Name{.value = "Sun"});
    registry.emplace<Light>(sun, aurore::world::default_light(LightType::Directional));

    // The player; its body follows at the end.
    const Entity player =
        aurore::test::add_sandbox_entity(registry, aurore::test::SandboxFamily::Course);
    registry.emplace<Transform>(player, Transform{.position = kPlayerStart});
    registry.emplace<Name>(player, Name{.value = "Player"});
    registry.emplace<CharacterController>(player, CharacterController{});

    // 0032 (ADR-0029 section 6), after the M28 elements so their records are unchanged. The
    // low-ceiling tunnel: two walls and a roof slab.
    const float tunnel_mid_z = (kTunnelNearZ + kTunnelFarZ) / 2.0F;
    const float tunnel_half_length = (kTunnelNearZ - kTunnelFarZ) / 2.0F;
    static_cast<void>(
        add_box(scene, "Tunnel Left Wall",
                {kTunnelX - 1.0F - kWallHalfThickness, kTunnelCeiling / 2.0F, tunnel_mid_z},
                {kWallHalfThickness, kTunnelCeiling / 2.0F, tunnel_half_length}, kSteel));
    static_cast<void>(
        add_box(scene, "Tunnel Right Wall",
                {kTunnelX + 1.0F + kWallHalfThickness, kTunnelCeiling / 2.0F, tunnel_mid_z},
                {kWallHalfThickness, kTunnelCeiling / 2.0F, tunnel_half_length}, kSteel));
    static_cast<void>(
        add_box(scene, "Tunnel Roof", {kTunnelX, kTunnelCeiling + 0.15F, tunnel_mid_z},
                {1.0F + (2.0F * kWallHalfThickness), 0.15F, tunnel_half_length}, kRock));
    // The pillar (0032).
    static_cast<void>(add_box(scene, "Pillar", kPillarCenter, kPillarHalfExtents, kSteel));

    // The follow camera (ADR-0029 sections 1 and 6): the component's defaults on its own root
    // entity, whose Transform does not place it.
    const Entity camera =
        aurore::test::add_sandbox_entity(registry, aurore::test::SandboxFamily::Course);
    registry.emplace<Transform>(camera, Transform{.position = {0.0F, 3.0F, 7.0F}});
    registry.emplace<Name>(camera, Name{.value = "Follow Camera"});
    registry.emplace<aurore::world::Camera>(camera, aurore::world::Camera{});

    // 0054:T008: the mannequin, after the others so that their records are unchanged.
    aurore::test::add_mannequin(scene, player, aurore::test::SandboxFamily::Course);
}

std::filesystem::path course_path() {
    return std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes" /
           "character_course.json";
}

Entity named(Registry& registry, const std::string& name) {
    for (auto [entity, value] : aurore::ecs::View<Name>(registry)) {
        if (value.value == name) {
            return entity;
        }
    }
    return kNullEntity;
}

void no_prepare(Scene& /*scene*/) {}

// The distances below are for a player of 5 m/s that reaches its speed at once.
void load_with_default_player(Scene& scene) {
    REQUIRE(scene.load(course_path()));
    Registry& registry = scene.registry();
    registry.get<CharacterController>(named(registry, "Player")) = CharacterController{};
}

// The committed course in Play, with helpers to place the player and drive it tick by tick.
struct CoursePlay {
    std::unique_ptr<Scene> scene = std::make_unique<Scene>();
    SelectionState selection;
    PlaySession session;
    Entity player = kNullEntity;

    CoursePlay() {
        load_with_default_player(*scene);
        REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
        player = session.character_entity();
        REQUIRE(player != kNullEntity);
    }
    CoursePlay(const CoursePlay&) = delete;
    CoursePlay& operator=(const CoursePlay&) = delete;
    CoursePlay(CoursePlay&&) = delete;
    CoursePlay& operator=(CoursePlay&&) = delete;
    ~CoursePlay() {
        static_cast<void>(session.stop(scene, selection));
    }

    Vec3 feet() {
        return scene->registry().get<Transform>(player).position;
    }
    // Moving the runtime Transform teleports the character at the next tick (ADR-0028 T002).
    void place(Vec3 position) {
        scene->registry().get<Transform>(player).position = position;
        run(20, ActionState{}); // settle
    }
    void run(int ticks, const ActionState& actions) {
        for (int i = 0; i < ticks; ++i) {
            REQUIRE(session.advance(scene, selection, kTick, actions).stepped);
        }
    }
    void walk(int ticks, float x, float y) {
        ActionState actions;
        actions.move = {.x = x, .y = y};
        run(ticks, actions);
    }
};

} // namespace

TEST_CASE("Write the character course scene", "[.][course-generate]") {
    Scene scene;
    build_course(scene);
    std::filesystem::create_directories(course_path().parent_path());
    REQUIRE(scene.save(course_path()));
    SUCCEED("wrote " + course_path().string());
}

TEST_CASE("The committed course loads with one usable character and static boxes",
          "[character][course]") {
    Scene scene;
    REQUIRE(scene.load(course_path()));
    Registry& registry = scene.registry();

    const Entity player = named(registry, "Player");
    REQUIRE(player != kNullEntity);
    CHECK(registry.get<CharacterController>(player) == aurore::test::mannequin_controller());
    CHECK(registry.get<aurore::world::Animator>(player) == aurore::test::mannequin_clips());
    CHECK(registry.get<Transform>(player).position == kPlayerStart);
    CHECK(aurore::world::classify_character(registry, player).has_value()); // eligible

    std::size_t characters = 0;
    for (auto [entity, controller] : aurore::ecs::View<CharacterController>(registry)) {
        static_cast<void>(controller);
        static_cast<void>(entity);
        ++characters;
    }
    CHECK(characters == 1);
    // Every box draws the built-in cube and is a physics body; only the crate moves. The two parts
    // of the player's model are the rest.
    std::size_t boxes = 0;
    std::size_t parts = 0;
    for (auto [entity, renderer] : aurore::ecs::View<MeshRenderer>(registry)) {
        if (renderer.mesh == aurore::test::mannequin_id()) {
            CHECK(registry.get<aurore::world::Parent>(entity).parent == player);
            ++parts;
            continue;
        }
        CHECK(renderer.mesh == aurore::editor::builtin_cube_id());
        CHECK(aurore::world::classify_physics_body(registry, entity).has_value());
        const bool crate = entity == named(registry, "Crate");
        CHECK((registry.get<RigidBody>(entity).motion_type == MotionType::Dynamic) == crate);
        ++boxes;
    }
    CHECK(boxes == 14);
    CHECK(parts == 2);
    CHECK(named(registry, "Sun") != kNullEntity);
    // The one follow camera (0032), with the component's defaults, chosen by Play.
    const Entity camera = named(registry, "Follow Camera");
    REQUIRE(camera != kNullEntity);
    CHECK(registry.get<aurore::world::Camera>(camera) == aurore::world::Camera{});
    const aurore::world::PlayCameraChoice choice = aurore::world::choose_play_camera(registry);
    CHECK(choice.chosen == camera);
    CHECK(choice.ignored.empty());
}

TEST_CASE("On the course the character stands, walks to the ledge and lands on the lower floor",
          "[character][course]") {
    CoursePlay play;
    play.run(30, ActionState{});
    CHECK(std::abs(play.feet().y) < 0.05F); // on the floor
    CHECK(std::abs(play.feet().x - kPlayerStart.x) < 1e-3F);

    // The middle lane, forward (-Z at the default yaw), off the ledge at z = -12.
    play.walk(180, 0.0F, 1.0F);
    CHECK(play.feet().z < kLedgeZ - 0.5F);
    play.run(60, ActionState{});
    CHECK(std::abs(play.feet().y - kLowerFloorTop) < 0.05F);
}

TEST_CASE("On the course the 0.2 m step is climbed and the 0.5 m one blocks",
          "[character][course]") {
    CoursePlay play;
    play.place({kLowStepX, 0.0F, kPlayerStart.z});
    play.walk(72, 0.0F, 1.0F); // 6 m at 5 m/s: onto the step
    CHECK(play.feet().z < kStepNearZ - 0.5F);
    CHECK(std::abs(play.feet().y - kLowStepHeight) < 0.05F);

    play.place({kHighStepX, 0.0F, kPlayerStart.z});
    play.walk(72, 0.0F, 1.0F);
    CHECK(play.feet().z > kStepNearZ); // stopped at the step's face (radius 0.3 m)
    CHECK(std::abs(play.feet().y) < 0.05F);
}

TEST_CASE("On the course the 30 degree slope is climbed and the 55 degree one is not",
          "[character][course]") {
    CoursePlay play;
    play.place({kGentleSlopeX, 0.0F, kPlayerStart.z});
    play.walk(120, 0.0F, 1.0F);
    CHECK(play.feet().y > 1.9F); // on the 2 m platform

    play.place({kSteepSlopeX, 0.0F, kPlayerStart.z});
    play.walk(120, 0.0F, 1.0F);
    CHECK(play.feet().y < 0.5F);
    CHECK(play.feet().z > kSlopeNearZ - 1.0F);
}

TEST_CASE("On the course steps, slopes and stairs show no fall, and the ledge does",
          "[character][course][animation]") {
    using aurore::animation::Motion;
    static const aurore::animation::Clip kFall{.name = "fall", .duration = 1.0F};
    const float speed = GENERATE(1.0F, 3.0F, 6.0F);
    CAPTURE(speed);
    auto scene = std::make_unique<Scene>();
    REQUIRE(scene->load(course_path()));
    Registry& authored = scene->registry();
    const Entity character = named(authored, "Player");
    authored.get<CharacterController>(character).walk_speed = speed;
    authored.get<CharacterController>(character).acceleration = 12.0F;
    // Ten stairs of 0.2 m, up and down again, where the tunnel is.
    for (const char* const name : {"Tunnel Left Wall", "Tunnel Right Wall", "Tunnel Roof"}) {
        authored.destroy(named(authored, name));
    }
    constexpr float kStair = 0.2F;
    for (int stair = 0; stair < 10; ++stair) {
        const float top = kStair * static_cast<float>(stair < 5 ? stair + 1 : 10 - stair);
        make_box(authored, authored.create(), "Stair",
                 {kTunnelX, top / 2.0F, -0.2F - (0.4F * static_cast<float>(stair))},
                 {1.0F, top / 2.0F, 0.2F}, kRock, Quat{1.0F, 0.0F, 0.0F, 0.0F},
                 RigidBody{.motion_type = MotionType::Static});
    }

    SelectionState selection;
    PlaySession session;
    session.set_clip_source([](const Registry&, Entity) {
        return std::optional(aurore::animation::CharacterClips{.fall = &kFall});
    });
    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
    const Entity player = session.character_entity();
    const auto falls = [&](Vec3 from, float forward, float distance) {
        scene->registry().get<Transform>(player).position = from;
        for (int tick = 0; tick < 30; ++tick) {
            REQUIRE(session.advance(scene, selection, kTick, ActionState{}).stepped);
        }
        ActionState walk;
        walk.move = {.x = 0.0F, .y = forward};
        const auto moved = [&] {
            return std::abs(scene->registry().get<Transform>(player).position.z - from.z);
        };
        bool fell = false;
        // Uphill it takes longer than the speed says.
        const int most = static_cast<int>(2.0F * 60.0F * distance / speed) + 30;
        for (int tick = 0; tick < most && moved() < distance; ++tick) {
            REQUIRE(session.advance(scene, selection, kTick, walk).stepped);
            fell |= session.animations().of(player).current.latest() == Motion::Fall;
        }
        CHECK(moved() >= distance);
        return fell;
    };
    CHECK_FALSE(falls({kLowStepX, 0.0F, -1.0F}, 1.0F, 5.0F)); // over the step, up and down
    CHECK_FALSE(falls({kGentleSlopeX, 0.0F, -1.0F}, 1.0F, 5.0F));
    CHECK_FALSE(falls({kGentleSlopeX, 2.0F, -6.5F}, -1.0F, 6.0F)); // and down
    CHECK_FALSE(falls({kTunnelX, 0.0F, 1.0F}, 1.0F, 6.0F));        // the stairs
    CHECK(falls({0.0F, 0.0F, -10.0F}, 1.0F, 3.5F));                // the ledge of 1.5 m
    REQUIRE(session.stop(scene, selection));
}

TEST_CASE("On the course walls stop the character head-on and it slides along them at an angle",
          "[character][course]") {
    CoursePlay play;
    // Head-on into the back wall's near face (z = -7.75).
    play.place({-4.0F, 0.0F, 0.0F});
    play.walk(120, 0.0F, 1.0F);
    CHECK(play.feet().z > kBackWallZ + kWallHalfThickness);
    CHECK(std::abs(play.feet().x + 4.0F) < 0.05F);

    // Left and forward into the side wall's inner face (x = -5.75): blocked in x, sliding in -Z.
    play.place({-5.0F, 0.0F, 0.0F});
    const float d = std::numbers::sqrt2_v<float> / 2.0F;
    play.walk(30, -d, d);
    CHECK(play.feet().x > kSideWallX + kWallHalfThickness);
    CHECK(play.feet().z < -1.0F);

    // Into the corner: stopped by both.
    play.walk(120, -d, d);
    CHECK(play.feet().x > kSideWallX + kWallHalfThickness);
    CHECK(play.feet().z > kBackWallZ + kWallHalfThickness);
}

TEST_CASE("On the course the character pushes the crate", "[character][course]") {
    CoursePlay play;
    const Entity crate = named(play.scene->registry(), "Crate");
    REQUIRE(crate != kNullEntity);
    play.place({kCrateStart.x, 0.0F, kCrateStart.z + 1.5F});
    const float before = play.scene->registry().get<Transform>(crate).position.z;
    play.walk(60, 0.0F, 1.0F);
    CHECK(play.scene->registry().get<Transform>(crate).position.z < before - 0.5F);
}

TEST_CASE("The view's yaw at Play start turns the course's walking direction",
          "[character][course]") {
    auto scene = std::make_unique<Scene>();
    load_with_default_player(*scene);
    SelectionState selection;
    PlaySession session;
    // A view looking along +X (from the -X side) makes forward +X.
    const float yaw = aurore::editor::reference_yaw_from_view({1.0F, -0.3F, 0.0F});
    REQUIRE(session.play(scene, selection, no_prepare, yaw).status == PlayStartStatus::Started);
    CHECK(session.reference_yaw() == yaw);
    const Entity player = session.character_entity();
    ActionState forward;
    forward.move = {.x = 0.0F, .y = 1.0F};
    for (int i = 0; i < 30; ++i) {
        REQUIRE(session.advance(scene, selection, kTick, ActionState{}).stepped);
    }
    const Vec3 start = scene->registry().get<Transform>(player).position;
    for (int i = 0; i < 24; ++i) { // 2 m
        REQUIRE(session.advance(scene, selection, kTick, forward).stepped);
    }
    const Vec3 end = scene->registry().get<Transform>(player).position;
    CHECK(std::abs((end.x - start.x) - 2.0F) < 0.05F);
    CHECK(std::abs(end.z - start.z) < 1e-3F);
    REQUIRE(session.stop(scene, selection));
    CHECK(session.reference_yaw() == 0.0F);
}

// 0032:T003 (ADR-0029 sections 2-6): the course's follow camera in Play.
namespace {

const aurore::simulation::CameraSystem& camera_of(const CoursePlay& play) {
    const aurore::simulation::CameraSystem* cameras = play.session.camera_system();
    REQUIRE(cameras != nullptr);
    REQUIRE(cameras->active());
    return *cameras;
}

} // namespace

TEST_CASE("On the course Play renders through the follow camera behind the player",
          "[character][course][camera]") {
    CoursePlay play;
    const Entity camera = named(play.scene->registry(), "Follow Camera");
    CHECK(camera_of(play).camera_entity() == camera);
    // The first frame is already behind the player (yaw 0: the camera on its +Z side), above it,
    // at the full distance in the open, looking toward it.
    const std::optional<aurore::core::Camera> view = play.session.follow_camera(16.0F / 9.0F);
    REQUIRE(view.has_value());
    CHECK(view->aspect == 16.0F / 9.0F);
    CHECK(std::abs(view->fov_radians - (60.0F * kDegrees)) < 1e-6F);
    CHECK(view->position.z > play.feet().z + 3.0F);
    CHECK(view->position.y > play.feet().y + 1.6F);
    CHECK(std::abs(view->position.x - play.feet().x) < 1e-4F);
    CHECK(camera_of(play).boom() == aurore::world::Camera{}.distance);
    CHECK((view->target - view->position).z < 0.0F);

    // Walking forward the camera follows, staying behind.
    play.walk(60, 0.0F, 1.0F);
    const std::optional<aurore::core::Camera> later = play.session.follow_camera(1.0F);
    REQUIRE(later.has_value());
    CHECK(later->position.z < view->position.z - 3.0F);
    CHECK(later->position.z > play.feet().z);
}

TEST_CASE("On the course `look` turns the camera and forward walks away from it",
          "[character][course][camera]") {
    CoursePlay play;
    const float sensitivity = aurore::world::Camera{}.sensitivity;
    // A quarter turn right in mouse counts: forward becomes +X.
    ActionState look;
    look.look = {.x = (std::numbers::pi_v<float> / 2.0F) / sensitivity, .y = 0.0F};
    play.run(1, look);
    CHECK(std::abs(camera_of(play).yaw() + (std::numbers::pi_v<float> / 2.0F)) < 1e-5F);
    CHECK(play.session.reference_yaw() == camera_of(play).yaw());
    play.run(30, ActionState{}); // the camera swings behind
    const Vec3 start = play.feet();
    play.walk(24, 0.0F, 1.0F); // 2 m at 5 m/s
    CHECK(std::abs((play.feet().x - start.x) - 2.0F) < 0.05F);
    CHECK(std::abs(play.feet().z - start.z) < 1e-3F);
    // The camera is on the -X side, behind the walking direction.
    const std::optional<aurore::core::Camera> view = play.session.follow_camera(1.0F);
    REQUIRE(view.has_value());
    CHECK(view->position.x < play.feet().x - 3.0F);
}

TEST_CASE("On the course the tunnel's ceiling pulls the camera in and it returns outside",
          "[character][course][camera]") {
    CoursePlay play;
    const float distance = aurore::world::Camera{}.distance;
    play.place({kTunnelX, 0.0F, (kTunnelNearZ + kTunnelFarZ) / 2.0F});
    play.run(60, ActionState{});
    CHECK(std::abs(play.feet().y) < 0.05F); // the character fits under the ceiling
    // The sphere (radius 0.2) rising at 15 degrees from the 1.6 m pivot meets the 2.2 m ceiling
    // after 0.4 / sin(15 degrees), about 1.55 m.
    const float pulled = camera_of(play).boom();
    CHECK(pulled < 1.6F);
    CHECK(pulled > 1.4F);
    const std::optional<aurore::core::Camera> inside = play.session.follow_camera(1.0F);
    REQUIRE(inside.has_value());
    CHECK(inside->position.y < kTunnelCeiling - 0.19F); // never through the roof

    // Out of the tunnel's near end (the camera behind, +Z, in the open): the boom grows back
    // smoothly, without jumping, to the full distance.
    play.walk(48, 0.0F, -1.0F); // 4 m backward to z = 1, the camera beyond the opening
    float previous = camera_of(play).boom();
    for (int i = 0; i < 120; ++i) {
        play.run(1, ActionState{});
        const float boom = camera_of(play).boom();
        CHECK(boom >= previous - 1e-5F);
        CHECK(boom - previous < 0.3F);
        previous = boom;
    }
    CHECK(std::abs(camera_of(play).boom() - distance) < 0.01F);
}

TEST_CASE("On the course the pillar between the player and the camera pulls it in",
          "[character][course][camera]") {
    CoursePlay play;
    // The player 2.5 m beyond the pillar (-Z): the camera behind it, at +Z, would be inside or
    // past the pillar.
    play.place({kPillarCenter.x, 0.0F, kPillarCenter.z - 2.5F});
    play.run(100, ActionState{}); // the boom's return after the pivot's move has settled
    // The sphere stops at the pillar's far face (2.2 m horizontally from the pivot) less its
    // radius.
    const float boom = camera_of(play).boom();
    const float horizontal = 2.5F - kPillarHalfExtents.z - 0.2F;
    CHECK(std::abs((boom * std::cos(15.0F * kDegrees)) - horizontal) < 0.05F);
    const std::optional<aurore::core::Camera> view = play.session.follow_camera(1.0F);
    REQUIRE(view.has_value());
    CHECK(view->position.z < kPillarCenter.z - kPillarHalfExtents.z);
}

TEST_CASE("On the course Pause freezes the camera with the player and Stop restores the scene",
          "[character][course][camera]") {
    auto scene = std::make_unique<Scene>();
    REQUIRE(scene->load(course_path()));
    const std::filesystem::path before_path =
        std::filesystem::temp_directory_path() /
        ("aurore_course_before_" + AssetId::generate().to_string() + ".json");
    const std::filesystem::path after_path =
        std::filesystem::temp_directory_path() /
        ("aurore_course_after_" + AssetId::generate().to_string() + ".json");
    REQUIRE(scene->save(before_path));
    SelectionState selection;
    PlaySession session;
    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
    ActionState walk_and_look;
    walk_and_look.move = {.x = 0.0F, .y = 1.0F};
    walk_and_look.look = {.x = 40.0F, .y = 10.0F};
    for (int i = 0; i < 20; ++i) {
        REQUIRE(session.advance(scene, selection, kTick, walk_and_look).stepped);
    }
    session.pause();
    const aurore::core::Camera paused = *session.follow_camera(1.0F);
    CHECK_FALSE(session.advance(scene, selection, 0.25F, walk_and_look).stepped);
    const aurore::core::Camera still = *session.follow_camera(1.0F);
    CHECK(still.position == paused.position);
    CHECK(still.target == paused.target);
    // Step advances both by one tick: the yaw turns by this tick's look and the camera moves.
    const float yaw = session.camera_system()->yaw();
    REQUIRE(session.step_once(scene, selection, walk_and_look).stepped);
    CHECK(std::abs(session.camera_system()->yaw() -
                   (yaw - (40.0F * aurore::world::Camera{}.sensitivity))) < 1e-6F);
    CHECK(session.follow_camera(1.0F)->position != paused.position);
    session.resume();

    REQUIRE(session.stop(scene, selection));
    CHECK_FALSE(session.follow_camera(1.0F).has_value());
    CHECK(session.camera_system() == nullptr);
    REQUIRE(scene->save(after_path));
    const auto text = [](const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    };
    CHECK(text(after_path) == text(before_path));
    std::error_code ignored;
    std::filesystem::remove(before_path, ignored);
    std::filesystem::remove(after_path, ignored);
}