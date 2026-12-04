// Behavioural tests of the character system (ADR-0028 sections 3-5 and 8): the movement rules
// from recorded per-tick action snapshots, the one-character and root-only rules, the body skip
// rule, edits while running and determinism, against the real Jolt backend, window- and ImGui-free.
#include <aurore/ecs/components.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/scene/hierarchy_components.hpp>
#include <aurore/simulation/character_system.hpp>
#include <aurore/simulation/physics_sync.hpp>

#include <algorithm>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <vector>

using aurore::core::Vec3;
using aurore::ecs::CharacterController;
using aurore::ecs::Collider;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Name;
using aurore::ecs::Registry;
using aurore::ecs::RigidBody;
using aurore::ecs::Transform;
using aurore::input::ActionState;
using aurore::input::Axis2;
using aurore::physics::BoxShape;
using aurore::physics::CharacterState;
using aurore::physics::GroundState;
using aurore::physics::MotionType;
using aurore::physics::PhysicsBackend;
using aurore::simulation::character_velocity;
using aurore::simulation::CharacterSystem;
using aurore::simulation::kCharacterAirControl;
using aurore::simulation::PhysicsSync;
using aurore::simulation::planar_move_direction;
using Catch::Matchers::WithinAbs;

namespace {

constexpr float kTick = 1.0F / 60.0F;
constexpr float kGravity = aurore::physics::kGravityMetersPerSecondSquared;
// Collide-and-slide keeps a small padding off surfaces.
constexpr float kContactTolerance = 0.05F;

ActionState moving(float x, float y) {
    ActionState actions;
    actions.move = Axis2{.x = x, .y = y};
    return actions;
}

ActionState jump_pressed() {
    ActionState actions;
    actions.jump = {.held = true, .pressed = true, .released = false};
    return actions;
}

ActionState jump_held() {
    ActionState actions;
    actions.jump = {.held = true, .pressed = false, .released = false};
    return actions;
}

Entity add_box(Registry& registry, Vec3 center, Vec3 half_extents,
               MotionType motion = MotionType::Static) {
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity, Transform{.position = center});
    registry.emplace<RigidBody>(entity, RigidBody{.motion_type = motion});
    registry.emplace<Collider>(entity, Collider{.shape = BoxShape{.half_extents = half_extents}});
    return entity;
}

Entity add_character(Registry& registry, Vec3 feet, const char* name = "Player",
                     CharacterController controller = {}) {
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity, Transform{.position = feet});
    registry.emplace<Name>(entity, Name{.value = name});
    registry.emplace<CharacterController>(entity, controller);
    return entity;
}

// The Play session's per-tick order over one registry/backend pair (ADR-0028 section 3).
struct World {
    Registry registry;
    std::unique_ptr<PhysicsBackend> backend = PhysicsBackend::create();
    std::unique_ptr<PhysicsSync> sync = std::make_unique<PhysicsSync>(registry, *backend);
    std::unique_ptr<CharacterSystem> characters =
        std::make_unique<CharacterSystem>(registry, *backend);

    World() {
        // A 40 m square floor whose top is y = 0.
        add_box(registry, {0.0F, -0.5F, 0.0F}, {20.0F, 0.5F, 20.0F});
    }
    World(const World&) = delete;
    World& operator=(const World&) = delete;
    World(World&&) = delete;
    World& operator=(World&&) = delete;
    ~World() {
        characters.reset();
        sync.reset();
    }

    void start() {
        sync->reconcile();
        characters->spawn();
    }
    void tick(const ActionState& actions = {}) {
        characters->before_tick(actions);
        sync->tick();
        characters->after_tick();
    }
    void run(const ActionState& actions, int ticks) {
        for (int i = 0; i < ticks; ++i) {
            tick(actions);
        }
    }
    [[nodiscard]] Vec3 feet(Entity entity) {
        return registry.get<Transform>(entity).position;
    }
};

float horizontal_length(Vec3 v) {
    return std::sqrt((v.x * v.x) + (v.z * v.z));
}

} // namespace

TEST_CASE("move maps to the ground plane relative to the reference yaw", "[character]") {
    const auto check_vec = [](Vec3 actual, Vec3 expected) {
        CHECK_THAT(actual.x, WithinAbs(expected.x, 1e-6));
        CHECK_THAT(actual.y, WithinAbs(expected.y, 1e-6));
        CHECK_THAT(actual.z, WithinAbs(expected.z, 1e-6));
    };
    // Yaw 0: forward is -Z, right is +X.
    check_vec(planar_move_direction({0.0F, 1.0F}, 0.0F), {0.0F, 0.0F, -1.0F});
    check_vec(planar_move_direction({1.0F, 0.0F}, 0.0F), {1.0F, 0.0F, 0.0F});
    // A quarter turn counter-clockwise seen from above: forward becomes -X, right becomes -Z.
    const float quarter = std::numbers::pi_v<float> / 2.0F;
    check_vec(planar_move_direction({0.0F, 1.0F}, quarter), {-1.0F, 0.0F, 0.0F});
    check_vec(planar_move_direction({1.0F, 0.0F}, quarter), {0.0F, 0.0F, -1.0F});
    // The length is move's (a normalized diagonal stays at 1).
    const float d = std::numbers::sqrt2_v<float> / 2.0F;
    CHECK_THAT(horizontal_length(planar_move_direction({d, d}, 0.7F)), WithinAbs(1.0, 1e-6));
    CHECK(planar_move_direction({0.0F, 0.0F}, 1.0F) == Vec3{0.0F});
}

TEST_CASE("The movement rule: immediate on the ground, jump on the pressed edge, gravity and air "
          "control in the air",
          "[character]") {
    const CharacterController controller{};
    const CharacterState grounded{.ground = GroundState::OnGround};

    SECTION("ground walking is immediate, at walk_speed, and stops on release") {
        const Vec3 v = character_velocity(grounded, moving(0.0F, 1.0F), controller, 0.0F);
        CHECK_THAT(v.z, WithinAbs(-controller.walk_speed, 1e-5));
        CHECK(v.x == 0.0F);
        CHECK_THAT(v.y, WithinAbs(-kGravity * kTick, 1e-6));
        CharacterState walking = grounded;
        walking.velocity = v;
        const Vec3 stopped = character_velocity(walking, ActionState{}, controller, 0.0F);
        CHECK(stopped.x == 0.0F);
        CHECK(stopped.z == 0.0F);
    }
    SECTION("jump fires only on its pressed edge while on the ground") {
        const float jump_speed = std::sqrt(2.0F * kGravity * controller.jump_height);
        CHECK(character_velocity(grounded, jump_pressed(), controller, 0.0F).y == jump_speed);
        CHECK(character_velocity(grounded, jump_held(), controller, 0.0F).y < 0.0F);
        const CharacterState airborne{.velocity = {0.0F, -1.0F, 0.0F},
                                      .ground = GroundState::InAir};
        CHECK_THAT(character_velocity(airborne, jump_pressed(), controller, 0.0F).y,
                   WithinAbs(-1.0F - (kGravity * kTick), 1e-6));
        const CharacterState steep{.ground = GroundState::OnSteepGround};
        CHECK(character_velocity(steep, jump_pressed(), controller, 0.0F).y < 0.0F);
    }
    SECTION("in the air gravity accumulates and air control closes 0.3 of the gap per tick") {
        const CharacterState airborne{.velocity = {2.0F, 3.0F, 0.0F}, .ground = GroundState::InAir};
        const Vec3 v = character_velocity(airborne, moving(-1.0F, 0.0F), controller, 0.0F);
        CHECK_THAT(v.y, WithinAbs(3.0F - (kGravity * kTick), 1e-6));
        const float wanted = -controller.walk_speed;
        CHECK_THAT(v.x, WithinAbs(2.0F + (kCharacterAirControl * (wanted - 2.0F)), 1e-5));
        CHECK(v.z == 0.0F);
    }
}

TEST_CASE("A spawned character walks at its speed, stops on release and is not faster diagonally",
          "[character]") {
    World world;
    const Entity player = add_character(world.registry, {0.0F, 0.0F, 0.0F});
    world.start();
    REQUIRE(world.characters->character_entity() == player);
    world.run({}, 10);
    const Vec3 start = world.feet(player);
    CHECK_THAT(start.y, WithinAbs(0.0, kContactTolerance));

    SECTION("forward for one second at 5 m/s") {
        world.run(moving(0.0F, 1.0F), 60);
        const Vec3 walked = world.feet(player);
        CHECK_THAT(walked.z - start.z, WithinAbs(-5.0, 0.1));
        CHECK_THAT(walked.x - start.x, WithinAbs(0.0, 1e-3));
        CHECK_THAT(walked.y, WithinAbs(0.0, kContactTolerance));
        // Releasing stops at once: no slide.
        world.tick();
        const Vec3 released = world.feet(player);
        world.run({}, 30);
        CHECK_THAT(world.feet(player).z, WithinAbs(released.z, 1e-3));
        CHECK_THAT(released.z, WithinAbs(walked.z, 1e-3));
    }
    SECTION("a normalized diagonal covers the same distance") {
        const float d = std::numbers::sqrt2_v<float> / 2.0F;
        world.run(moving(d, d), 60);
        const Vec3 walked = world.feet(player);
        CHECK_THAT(horizontal_length(walked - start), WithinAbs(5.0, 0.1));
        CHECK_THAT(walked.x - start.x, WithinAbs(-(walked.z - start.z), 1e-3));
    }
    SECTION("the reference yaw turns the direction") {
        world.characters->set_reference_yaw(std::numbers::pi_v<float> / 2.0F);
        world.run(moving(0.0F, 1.0F), 30);
        const Vec3 walked = world.feet(player);
        CHECK_THAT(walked.x - start.x, WithinAbs(-2.5, 0.1));
        CHECK_THAT(walked.z - start.z, WithinAbs(0.0, 1e-3));
    }
}

TEST_CASE("A character jumps to its height only from the ground, once per press, and lands",
          "[character]") {
    World world;
    const Entity player = add_character(world.registry, {0.0F, 0.0F, 0.0F}, "Player",
                                        CharacterController{.jump_height = 1.2F});
    world.start();
    world.run({}, 10);
    const float ground = world.feet(player).y;

    world.tick(jump_pressed());
    float peak = world.feet(player).y;
    bool pressed_again_in_air = false;
    for (int i = 0; i < 90; ++i) {
        // Holding jump never repeats it; pressing it again in the air does nothing.
        const bool press = i == 10;
        pressed_again_in_air = pressed_again_in_air || press;
        world.tick(press ? jump_pressed() : jump_held());
        peak = std::max(peak, world.feet(player).y);
    }
    CHECK(pressed_again_in_air);
    // Discrete ticks overshoot sqrt(2 g h)'s height by about half a tick of motion.
    CHECK_THAT(peak - ground, WithinAbs(1.2, 0.1));
    CHECK_THAT(world.feet(player).y, WithinAbs(ground, kContactTolerance));

    // Still held after landing: no new jump.
    world.run(jump_held(), 30);
    CHECK_THAT(world.feet(player).y, WithinAbs(ground, kContactTolerance));
    // A new press jumps again.
    world.tick(jump_pressed());
    world.run({}, 5);
    CHECK(world.feet(player).y > ground + 0.3F);
}

TEST_CASE("A character with nothing under it falls and lands; walls stop it", "[character]") {
    World world;
    SECTION("falls from 3 m and lands on the floor") {
        const Entity player = add_character(world.registry, {0.0F, 3.0F, 0.0F});
        world.start();
        world.run({}, 20);
        const float falling = world.feet(player).y;
        CHECK(falling < 3.0F);
        CHECK(falling > 0.5F);
        world.run({}, 100);
        CHECK_THAT(world.feet(player).y, WithinAbs(0.0, kContactTolerance));
    }
    SECTION("a wall stops it at the highest speed and it slides along it at an angle") {
        // A wall whose face is at z = -3.
        add_box(world.registry, {0.0F, 1.0F, -3.5F}, {10.0F, 1.0F, 0.5F});
        const Entity player = add_character(world.registry, {0.0F, 0.0F, 0.0F}, "Player",
                                            CharacterController{.walk_speed = 20.0F});
        world.start();
        world.run(moving(0.0F, 1.0F), 60);
        const float radius = CharacterController{}.radius;
        CHECK_THAT(world.feet(player).z, WithinAbs(-3.0F + radius, kContactTolerance));
        const float d = std::numbers::sqrt2_v<float> / 2.0F;
        const float x_before = world.feet(player).x;
        world.run(moving(d, d), 30);
        CHECK(world.feet(player).x > x_before + 2.0F);
        CHECK(world.feet(player).z > -3.0F);
    }
}

TEST_CASE("The component's step height reaches the character", "[character]") {
    World world;
    // A 0.3 m step from x = 1 to x = 3. The capsule's rounded bottom rides an edge a little
    // above the step height (about 0.1 m with the default radius and slope, measured in T002 and
    // recorded in ADR-0028 "As built"), so the blocked case is a step well above it.
    add_box(world.registry, {2.0F, 0.15F, -5.0F}, {1.0F, 0.15F, 3.0F});
    SECTION("0.3 m (the default): climbs it") {
        const Entity player = add_character(world.registry, {-1.0F, 0.0F, -5.0F});
        world.start();
        world.run({}, 5);
        world.run(moving(1.0F, 0.0F), 36); // 3 m: onto the step's middle
        CHECK_THAT(world.feet(player).y, WithinAbs(0.3, kContactTolerance));
        CHECK(world.feet(player).x > 1.5F);
    }
    SECTION("0.1 m: the step stops it") {
        const Entity player = add_character(world.registry, {-1.0F, 0.0F, -5.0F}, "Player",
                                            CharacterController{.step_height = 0.1F});
        world.start();
        world.run({}, 5);
        world.run(moving(1.0F, 0.0F), 36);
        CHECK(world.feet(player).y < 0.05F);
        CHECK(world.feet(player).x < 1.0F);
    }
}

TEST_CASE("Play takes one root character in entity order and a character is never a body",
          "[character]") {
    World world;
    SECTION("the first eligible entity in index order; a child and an invalid one are skipped") {
        const Entity child_parent = world.registry.create();
        world.registry.emplace<Transform>(child_parent);
        const Entity child = add_character(world.registry, {0.0F, 0.0F, 3.0F}, "Child");
        world.registry.emplace<aurore::scene::Parent>(
            child, aurore::scene::Parent{.parent = child_parent});
        const Entity invalid = add_character(world.registry, {0.0F, 0.0F, 4.0F}, "Invalid",
                                             CharacterController{.radius = -1.0F});
        const Entity first = add_character(world.registry, {0.0F, 0.0F, 0.0F}, "First");
        const Entity second = add_character(world.registry, {2.0F, 0.0F, 0.0F}, "Second");
        world.start();
        CHECK(world.characters->character_entity() == first);
        world.run(moving(1.0F, 0.0F), 30);
        CHECK(world.feet(first).x > 2.0F);
        // The ignored ones never move.
        CHECK(world.feet(second) == Vec3{2.0F, 0.0F, 0.0F});
        CHECK(world.feet(child) == Vec3{0.0F, 0.0F, 3.0F});
        CHECK(world.feet(invalid) == Vec3{0.0F, 0.0F, 4.0F});
    }
    SECTION("a character with a dynamic rigid body and a collider is not simulated as a body") {
        const Entity player = add_character(world.registry, {0.0F, 2.0F, 0.0F});
        world.registry.emplace<RigidBody>(player, RigidBody{.motion_type = MotionType::Dynamic});
        world.registry.emplace<Collider>(player, Collider{});
        world.start();
        CHECK(world.characters->character_entity() == player);
        world.run({}, 120);
        // It fell as a character (feet on the floor, upright), not as a 1 m box.
        CHECK_THAT(world.feet(player).y, WithinAbs(0.0, kContactTolerance));
        CHECK(world.registry.get<Transform>(player).rotation == glm::quat{1.0F, 0.0F, 0.0F, 0.0F});
    }
    SECTION("a scene without a character runs as before") {
        const Entity box =
            add_box(world.registry, {0.0F, 2.0F, 0.0F}, {0.5F, 0.5F, 0.5F}, MotionType::Dynamic);
        world.start();
        CHECK(world.characters->character_entity() == kNullEntity);
        world.run(moving(1.0F, 1.0F), 120);
        CHECK_THAT(world.feet(box).y, WithinAbs(0.5, 0.02));
    }
}

TEST_CASE(
    "Edits while running: a moved Transform teleports, a changed capsule recreates, a removed "
    "component or entity drops the character",
    "[character]") {
    World world;
    const Entity player = add_character(world.registry, {0.0F, 0.0F, 0.0F});
    world.start();
    world.run({}, 10);

    SECTION("moving the Transform teleports the character") {
        world.registry.get<Transform>(player).position = {5.0F, 0.0F, 5.0F};
        world.run({}, 5);
        CHECK_THAT(world.feet(player).x, WithinAbs(5.0, 1e-3));
        CHECK_THAT(world.feet(player).z, WithinAbs(5.0, 1e-3));
    }
    SECTION("a changed capsule is recreated where the entity is and keeps moving") {
        world.registry.get<CharacterController>(player).radius = 0.5F;
        world.registry.get<CharacterController>(player).walk_speed = 2.0F;
        world.run(moving(1.0F, 0.0F), 60);
        CHECK(world.characters->character_entity() == player);
        CHECK_THAT(world.feet(player).x, WithinAbs(2.0, 0.1));
    }
    SECTION("a walk_speed change applies without recreation") {
        world.registry.get<CharacterController>(player).walk_speed = 1.0F;
        world.run(moving(1.0F, 0.0F), 60);
        CHECK_THAT(world.feet(player).x, WithinAbs(1.0, 0.05));
    }
    SECTION("removing the component drops the character; the entity stays where it was") {
        world.run(moving(1.0F, 0.0F), 30);
        const Vec3 last = world.feet(player);
        world.registry.remove<CharacterController>(player);
        world.run(moving(1.0F, 0.0F), 30);
        CHECK(world.characters->character_entity() == kNullEntity);
        CHECK(world.feet(player) == last);
        // Adding it back does not respawn before the next spawn().
        world.registry.emplace<CharacterController>(player);
        world.run(moving(1.0F, 0.0F), 10);
        CHECK(world.feet(player) == last);
    }
    SECTION("deleting the entity drops the character") {
        world.registry.destroy(player);
        world.run(moving(1.0F, 0.0F), 10);
        CHECK(world.characters->character_entity() == kNullEntity);
    }
    SECTION("an invalid value drops the character") {
        world.registry.get<CharacterController>(player).height = 0.1F;
        world.tick();
        CHECK(world.characters->character_entity() == kNullEntity);
    }
}

TEST_CASE("A recorded action sequence gives bit-equal positions in two runs", "[character]") {
    const auto run = [] {
        World world;
        add_box(world.registry, {0.0F, 0.5F, -4.0F}, {3.0F, 0.5F, 0.5F});
        add_box(world.registry, {2.0F, 0.5F, 0.0F}, {0.25F, 0.25F, 0.25F}, MotionType::Dynamic);
        const Entity player = add_character(world.registry, {0.0F, 0.0F, 0.0F});
        world.start();
        world.characters->set_reference_yaw(0.3F);
        std::vector<std::uint32_t> bits;
        for (int i = 0; i < 240; ++i) {
            ActionState actions = moving(std::sin(static_cast<float>(i) * 0.05F), 0.8F);
            if (i % 50 == 5) {
                actions.jump = {.held = true, .pressed = true, .released = false};
            }
            world.tick(actions);
            const Vec3 feet = world.feet(player);
            bits.push_back(std::bit_cast<std::uint32_t>(feet.x));
            bits.push_back(std::bit_cast<std::uint32_t>(feet.y));
            bits.push_back(std::bit_cast<std::uint32_t>(feet.z));
        }
        return bits;
    };
    const auto first = run();
    CHECK(first == run());
}
