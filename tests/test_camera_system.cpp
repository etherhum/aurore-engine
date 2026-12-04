// Behavioural tests of the follow camera (0032:T002, ADR-0029 sections 2, 3 and 5): the start
// placement, `look` signs, sensitivity and pitch limits, exact per-tick follow damping without
// snapping, the sphere-cast pull-in and its smooth return, forward walking away from the camera,
// edits while running, losing the camera, no scene mutation and determinism over recorded actions,
// against the real Jolt backend, window- and ImGui-free.
#include <aurore/core/logging.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/simulation/camera_system.hpp>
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
#include <spdlog/sinks/ostream_sink.h>
#include <sstream>
#include <string>
#include <vector>

using aurore::core::Vec3;
using aurore::ecs::Camera;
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
using aurore::physics::MotionType;
using aurore::physics::PhysicsBackend;
using aurore::simulation::camera_tick_fraction;
using aurore::simulation::camera_view_direction;
using aurore::simulation::CameraSystem;
using aurore::simulation::CharacterSystem;
using aurore::simulation::kCameraInitialPitchDegrees;
using aurore::simulation::kCameraReturnSeconds;
using aurore::simulation::PhysicsSync;
using aurore::simulation::planar_move_direction;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr float kTick = 1.0F / 60.0F;
constexpr float kDegrees = std::numbers::pi_v<float> / 180.0F;

ActionState looking(float x, float y) {
    ActionState actions;
    actions.look = Axis2{.x = x, .y = y};
    return actions;
}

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

Entity add_box(Registry& registry, Vec3 center, Vec3 half_extents) {
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity, Transform{.position = center});
    registry.emplace<RigidBody>(entity, RigidBody{.motion_type = MotionType::Static});
    registry.emplace<Collider>(entity, Collider{.shape = BoxShape{.half_extents = half_extents}});
    return entity;
}

// Captures what the "Simulation" logger writes while it lives.
class SimulationLogCapture {
public:
    SimulationLogCapture()
        : logger_(aurore::core::Log::category("Simulation")),
          sink_(std::make_shared<spdlog::sinks::ostream_sink_mt>(stream_, true)) {
        logger_->sinks().push_back(sink_);
    }
    ~SimulationLogCapture() {
        std::erase(logger_->sinks(), sink_);
    }
    SimulationLogCapture(const SimulationLogCapture&) = delete;
    SimulationLogCapture& operator=(const SimulationLogCapture&) = delete;
    SimulationLogCapture(SimulationLogCapture&&) = delete;
    SimulationLogCapture& operator=(SimulationLogCapture&&) = delete;

    [[nodiscard]] std::size_t count(const std::string& needle) const {
        const std::string text = stream_.str();
        std::size_t found = 0;
        for (std::size_t at = text.find(needle); at != std::string::npos;
             at = text.find(needle, at + needle.size())) {
            ++found;
        }
        return found;
    }

private:
    std::ostringstream stream_;
    std::shared_ptr<spdlog::logger> logger_;
    std::shared_ptr<spdlog::sinks::ostream_sink_mt> sink_;
};

// The Play session's per-tick order over one registry/backend pair (ADR-0029 section 5): camera
// look, the camera yaw as the reference, character velocity, one physics tick, write-back, camera
// follow.
struct World {
    Registry registry;
    std::unique_ptr<PhysicsBackend> backend = PhysicsBackend::create();
    std::unique_ptr<PhysicsSync> sync = std::make_unique<PhysicsSync>(registry, *backend);
    std::unique_ptr<CharacterSystem> characters =
        std::make_unique<CharacterSystem>(registry, *backend);
    std::unique_ptr<CameraSystem> camera = std::make_unique<CameraSystem>(registry, *backend);
    Entity player = kNullEntity;

    // A 40 m floor whose top is y = 0, a character at `feet` and, unless `with_camera` is false, a
    // camera with `settings` on the character's entity.
    explicit World(Camera settings = {}, Vec3 feet = {0.0F, 0.0F, 0.0F}, bool with_camera = true) {
        add_box(registry, {0.0F, -0.5F, 0.0F}, {20.0F, 0.5F, 20.0F});
        player = registry.create();
        registry.emplace<Transform>(player, Transform{.position = feet});
        registry.emplace<Name>(player, Name{.value = "Player"});
        registry.emplace<CharacterController>(player);
        if (with_camera) {
            registry.emplace<Camera>(player, settings);
        }
    }
    World(const World&) = delete;
    World& operator=(const World&) = delete;
    World(World&&) = delete;
    World& operator=(World&&) = delete;
    ~World() {
        camera.reset();
        characters.reset();
        sync.reset();
    }

    void start(float yaw = 0.0F) {
        sync->reconcile();
        characters->spawn();
        characters->set_reference_yaw(yaw);
        camera->start(characters->character_entity(), yaw);
    }
    void tick(const ActionState& actions = {}) {
        camera->apply_look(actions);
        if (camera->active()) {
            characters->set_reference_yaw(camera->yaw());
        }
        characters->before_tick(actions);
        sync->tick();
        characters->after_tick();
        camera->follow(characters->character_entity());
    }
    void run(const ActionState& actions, int ticks) {
        for (int i = 0; i < ticks; ++i) {
            tick(actions);
        }
    }
    [[nodiscard]] Vec3 feet() {
        return registry.get<Transform>(player).position;
    }
    [[nodiscard]] Vec3 camera_position() {
        return camera->view(1.0F)->position;
    }
};

void check_vec(Vec3 actual, Vec3 expected, double tolerance = 1e-5) {
    CHECK_THAT(actual.x, WithinAbs(expected.x, tolerance));
    CHECK_THAT(actual.y, WithinAbs(expected.y, tolerance));
    CHECK_THAT(actual.z, WithinAbs(expected.z, tolerance));
}

std::vector<std::uint32_t> bits(Vec3 v) {
    return {std::bit_cast<std::uint32_t>(v.x), std::bit_cast<std::uint32_t>(v.y),
            std::bit_cast<std::uint32_t>(v.z)};
}

} // namespace

TEST_CASE("The camera's tick fraction and view direction follow ADR-0029's conventions",
          "[camera]") {
    CHECK(camera_tick_fraction(0.0F) == 1.0F);
    CHECK(camera_tick_fraction(-1.0F) == 1.0F);
    CHECK_THAT(camera_tick_fraction(0.1F), WithinRel(1.0F - std::exp(-kTick / 0.1F), 1e-6F));
    CHECK(camera_tick_fraction(2.0F) > 0.0F);
    CHECK(camera_tick_fraction(2.0F) < camera_tick_fraction(0.1F));

    // Yaw 0 looks along -Z (planar_move_direction's forward); a positive pitch looks down.
    check_vec(camera_view_direction(0.0F, 0.0F), {0.0F, 0.0F, -1.0F});
    const float quarter = std::numbers::pi_v<float> / 2.0F;
    check_vec(camera_view_direction(quarter, 0.0F), planar_move_direction({0.0F, 1.0F}, quarter));
    const Vec3 down = camera_view_direction(0.3F, 30.0F * kDegrees);
    CHECK(down.y < 0.0F);
    CHECK_THAT(std::sqrt((down.x * down.x) + (down.y * down.y) + (down.z * down.z)),
               WithinAbs(1.0, 1e-6));
}

TEST_CASE("Play start places the camera behind the character at once", "[camera]") {
    World world(Camera{.distance = 5.0F, .pivot_height = 1.5F});
    world.start(0.4F);
    REQUIRE(world.camera->active());
    CHECK(world.camera->camera_entity() == world.player);
    CHECK(world.camera->yaw() == 0.4F);
    CHECK_THAT(world.camera->pitch(), WithinAbs(kCameraInitialPitchDegrees * kDegrees, 1e-6));
    check_vec(world.camera->pivot(), world.feet() + Vec3{0.0F, 1.5F, 0.0F});
    CHECK(world.camera->boom() == 5.0F); // nothing in the way

    const auto view = world.camera->view(1.5F);
    REQUIRE(view.has_value());
    const Vec3 direction = camera_view_direction(0.4F, world.camera->pitch());
    check_vec(view->position, world.camera->pivot() - (5.0F * direction));
    check_vec(view->target - view->position, direction);
    CHECK(view->aspect == 1.5F);
    CHECK_THAT(view->fov_radians, WithinAbs(60.0F * kDegrees, 1e-6));
    CHECK(view->near_plane == Camera{}.near_plane);
    CHECK(view->far_plane == Camera{}.far_plane);
    // Behind and above: the camera sits opposite the yaw's forward and higher than the pivot.
    const Vec3 forward = planar_move_direction({0.0F, 1.0F}, 0.4F);
    const Vec3 offset = view->position - world.camera->pivot();
    CHECK((offset.x * forward.x) + (offset.z * forward.z) < 0.0F);
    CHECK(offset.y > 0.0F);

    // Limits that exclude 15 degrees clamp the start pitch.
    World high(Camera{.min_pitch_degrees = 30.0F, .max_pitch_degrees = 60.0F});
    high.start();
    CHECK_THAT(high.camera->pitch(), WithinAbs(30.0F * kDegrees, 1e-6));
}

TEST_CASE("look turns the camera with its signs and sensitivity within the pitch limits",
          "[camera]") {
    World world(
        Camera{.min_pitch_degrees = -20.0F, .max_pitch_degrees = 40.0F, .sensitivity = 0.01F});
    world.start();
    const float yaw = world.camera->yaw();
    const float pitch = world.camera->pitch();

    // Mouse right turns right (yaw decreases), mouse up looks up (the elevation goes down).
    world.tick(looking(10.0F, 0.0F));
    CHECK_THAT(world.camera->yaw(), WithinAbs(yaw - 0.1F, 1e-6));
    CHECK(world.camera->pitch() == pitch);
    world.tick(looking(0.0F, 5.0F));
    CHECK_THAT(world.camera->pitch(), WithinAbs(pitch - 0.05F, 1e-6));
    // Turning right moves the view's forward toward +X from -Z.
    CHECK(camera_view_direction(world.camera->yaw(), 0.0F).x > 0.0F);

    // The limits hold however far the mouse goes.
    world.tick(looking(0.0F, 1000.0F));
    CHECK_THAT(world.camera->pitch(), WithinAbs(-20.0F * kDegrees, 1e-6));
    world.tick(looking(0.0F, -1000.0F));
    CHECK_THAT(world.camera->pitch(), WithinAbs(40.0F * kDegrees, 1e-6));
    // No smoothing: no look, no turn.
    const float settled = world.camera->yaw();
    world.tick();
    CHECK(world.camera->yaw() == settled);
}

TEST_CASE("The pivot follows by an exact per-tick exponential, without snapping on a jump",
          "[camera]") {
    World world(Camera{.follow_damping = 0.2F});
    world.start();
    world.run({}, 30); // settle on the floor
    const float fraction = camera_tick_fraction(0.2F);

    // A jump: each tick the pivot closes exactly `fraction` of its gap to the feet + height.
    world.tick(jump_pressed());
    float largest_lag = 0.0F;
    for (int i = 0; i < 40; ++i) {
        const Vec3 before = world.camera->pivot();
        world.tick();
        const Vec3 target = world.feet() + Vec3{0.0F, Camera{}.pivot_height, 0.0F};
        check_vec(world.camera->pivot(), before + (fraction * (target - before)), 1e-5);
        largest_lag = std::max(largest_lag, std::abs(target.y - world.camera->pivot().y));
    }
    CHECK(largest_lag > 0.05F); // it trails: no snap
    world.run({}, 120);         // landed and settled
    check_vec(world.camera->pivot(), world.feet() + Vec3{0.0F, Camera{}.pivot_height, 0.0F}, 1e-3);

    // A walk and a stop: the pivot trails while walking and closes in after the stop.
    world.run(moving(0.0F, 1.0F), 30);
    const Vec3 walking_target = world.feet() + Vec3{0.0F, Camera{}.pivot_height, 0.0F};
    CHECK(std::abs(walking_target.z - world.camera->pivot().z) > 0.1F);
    world.run({}, 120);
    check_vec(world.camera->pivot(), world.feet() + Vec3{0.0F, Camera{}.pivot_height, 0.0F}, 1e-3);

    // Zero damping follows at once.
    World immediate(Camera{.follow_damping = 0.0F});
    immediate.start();
    immediate.run(moving(1.0F, 0.0F), 10);
    check_vec(immediate.camera->pivot(), immediate.feet() + Vec3{0.0F, Camera{}.pivot_height, 0.0F},
              1e-5);
}

TEST_CASE("move forward walks away from the camera, following its live yaw", "[camera]") {
    World world;
    world.start(0.0F);
    world.run({}, 10);
    for (const float turn : {0.0F, 300.0F, -700.0F}) {
        world.tick(looking(turn, 0.0F)); // sensitivity 0.0025 rad per count
        const Vec3 start = world.feet();
        const Vec3 camera_before = world.camera_position();
        world.run(moving(0.0F, 1.0F), 30);
        const Vec3 walked = world.feet() - start;
        const Vec3 forward = planar_move_direction({0.0F, 1.0F}, world.camera->yaw());
        const float along = (walked.x * forward.x) + (walked.z * forward.z);
        const float across = (walked.x * forward.z) - (walked.z * forward.x);
        INFO(turn);
        CHECK(along > 1.0F);
        CHECK(std::abs(across) < 1e-3F);
        // Away from where the camera was.
        const Vec3 away = start - camera_before;
        CHECK((walked.x * away.x) + (walked.z * away.z) > 0.0F);
    }
}

TEST_CASE("A wall behind the character pulls the camera in at once and it returns smoothly",
          "[camera]") {
    World world(Camera{.distance = 4.0F, .collision_radius = 0.2F});
    // Behind the character at yaw 0 is +Z: a wall whose near face is at z = 1.75.
    const Entity wall = add_box(world.registry, {0.0F, 2.5F, 2.0F}, {5.0F, 2.5F, 0.25F});
    world.start(0.0F);
    world.run({}, 10);

    const float pulled = world.camera->boom();
    CHECK(pulled < 4.0F);
    CHECK(pulled > 0.5F);
    // The camera sphere stays in front of the wall, never through it.
    CHECK(world.camera_position().z + 0.2F <= 1.75F + 1e-3F);
    // Holding still keeps it there.
    world.run({}, 30);
    CHECK_THAT(world.camera->boom(), WithinAbs(pulled, 1e-4));

    // Walking backward toward the wall shortens it each tick at once.
    float previous = world.camera->boom();
    for (int i = 0; i < 12; ++i) {
        world.tick(moving(0.0F, -1.0F));
        CHECK(world.camera->boom() <= previous + 1e-4F);
        CHECK(world.camera_position().z + 0.2F <= 1.75F + 1e-3F);
        previous = world.camera->boom();
    }

    // The wall goes: the boom returns by the 0.3 s exponential, not at once, and reaches 4 m.
    world.registry.destroy(wall);
    const float fraction = camera_tick_fraction(kCameraReturnSeconds);
    previous = world.camera->boom();
    world.tick();
    CHECK_THAT(world.camera->boom(), WithinAbs(previous + (fraction * (4.0F - previous)), 1e-5));
    CHECK(world.camera->boom() < 4.0F);
    for (int i = 0; i < 120; ++i) {
        previous = world.camera->boom();
        world.tick();
        CHECK(world.camera->boom() >= previous);
    }
    CHECK_THAT(world.camera->boom(), WithinAbs(4.0F, 1e-2));
}

TEST_CASE("A low ceiling over the pivot pulls the camera in and never lets it through",
          "[camera]") {
    // A slab whose underside is at y = 2.1 over the character: looking down from 15 degrees the
    // boom rises into it. The lowest pitch is level, so looking up cannot reach the floor.
    World world(Camera{.distance = 6.0F,
                       .pivot_height = 1.6F,
                       .min_pitch_degrees = 0.0F,
                       .collision_radius = 0.2F});
    add_box(world.registry, {0.0F, 2.35F, 0.0F}, {8.0F, 0.25F, 8.0F});
    world.start(0.0F);
    world.run({}, 5);
    CHECK(world.camera->boom() < 6.0F);
    CHECK(world.camera_position().y + 0.2F <= 2.1F + 1e-3F);
    // Looking up to level lowers the camera under the slab and lets the boom lengthen again.
    world.run(looking(0.0F, 100.0F), 120);
    CHECK(world.camera->pitch() == 0.0F);
    CHECK(world.camera->boom() > 5.9F);
}

TEST_CASE("Camera edits while running apply on the next tick", "[camera]") {
    World world;
    world.start();
    world.run({}, 5);
    auto& settings = world.registry.get<Camera>(world.player);

    settings.distance = 8.0F;
    world.tick();
    CHECK(world.camera->boom() > 4.0F);
    CHECK(world.camera->boom() < 8.0F); // it returns smoothly
    world.run({}, 150);
    CHECK_THAT(world.camera->boom(), WithinAbs(8.0F, 1e-2));
    settings.distance = 2.0F;
    world.tick();
    CHECK(world.camera->boom() == 2.0F); // a shorter boom applies at once

    settings.max_pitch_degrees = 5.0F;
    world.tick();
    CHECK_THAT(world.camera->pitch(), WithinAbs(5.0F * kDegrees, 1e-6));
    settings.fov_degrees = 90.0F;
    world.tick();
    CHECK_THAT(world.camera->view(1.0F)->fov_radians, WithinAbs(90.0F * kDegrees, 1e-6));
}

TEST_CASE("Play takes the first eligible camera, warns about the others and loses a removed one",
          "[camera]") {
    World world;
    const Entity second = world.registry.create();
    world.registry.emplace<Name>(second, Name{.value = "Spare"});
    world.registry.emplace<Camera>(second);
    const Entity bad = world.registry.create();
    world.registry.emplace<Camera>(bad, Camera{.distance = -1.0F});
    {
        const SimulationLogCapture log;
        world.start();
        CHECK(world.camera->camera_entity() == world.player);
        CHECK(log.count("Ignoring the camera of entity " + std::to_string(second.index) +
                        " (\"Spare\"): Play uses one camera") == 1);
        CHECK(log.count("Ignoring the camera of entity " + std::to_string(bad.index) +
                        ": Not a Play camera: the Camera has an invalid value.") == 1);
    }

    // An invalid edit loses the camera (one warning); another camera is not chosen.
    {
        const SimulationLogCapture log;
        world.registry.get<Camera>(world.player).sensitivity = 0.0F;
        world.tick();
        world.tick();
        CHECK_FALSE(world.camera->active());
        CHECK_FALSE(world.camera->view(1.0F).has_value());
        CHECK(log.count("is no longer the Play camera") == 1);
    }
    // The character still walks, now relative to the last reference yaw.
    const Vec3 before = world.feet();
    world.run(moving(0.0F, 1.0F), 10);
    CHECK(world.feet().z < before.z);

    // A deleted camera entity.
    World deleted;
    const Entity holder = deleted.registry.create();
    deleted.registry.emplace<Camera>(holder);
    deleted.registry.remove<Camera>(deleted.player);
    deleted.start();
    REQUIRE(deleted.camera->camera_entity() == holder);
    const SimulationLogCapture log;
    deleted.registry.destroy(holder);
    deleted.tick();
    CHECK_FALSE(deleted.camera->active());
    CHECK(log.count("the entity was deleted.") == 1);
}

TEST_CASE("Without a camera or a character the camera system stays inactive", "[camera]") {
    World no_camera({}, {0.0F, 0.0F, 0.0F}, false);
    no_camera.start();
    CHECK_FALSE(no_camera.camera->active());
    const Vec3 before = no_camera.feet();
    no_camera.run(moving(0.0F, 1.0F), 10);
    CHECK(no_camera.feet().z < before.z); // M28's rule: the start yaw, forward is -Z

    World no_character;
    no_character.registry.remove<CharacterController>(no_character.player);
    no_character.start();
    CHECK_FALSE(no_character.camera->active());

    // A character deleted during Play: the camera stays where it was and keeps working.
    World lost;
    lost.start();
    lost.run({}, 5);
    const Vec3 pivot = lost.camera->pivot();
    const Entity other = lost.registry.create();
    lost.registry.emplace<Camera>(other);
    lost.registry.remove<Camera>(lost.player);
    lost.camera->start(lost.player, 0.0F);
    REQUIRE(lost.camera->camera_entity() == other);
    lost.registry.destroy(lost.player);
    lost.tick(looking(10.0F, 0.0F));
    CHECK(lost.camera->active());
    check_vec(lost.camera->pivot(), pivot);
}

TEST_CASE("The camera system never writes to the scene", "[camera]") {
    World world;
    add_box(world.registry, {0.0F, 2.5F, 2.0F}, {5.0F, 2.5F, 0.25F});
    world.start();
    const Camera settings = world.registry.get<Camera>(world.player);
    const Transform transform = world.registry.get<Transform>(world.player);
    // Only the camera runs (no character or physics tick): nothing in the registry changes.
    for (int i = 0; i < 20; ++i) {
        world.camera->apply_look(looking(7.0F, -3.0F));
        world.camera->follow(world.player);
    }
    CHECK(world.registry.get<Camera>(world.player) == settings);
    CHECK(bits(world.registry.get<Transform>(world.player).position) == bits(transform.position));
    CHECK(world.registry.get<Transform>(world.player).rotation == transform.rotation);
    CHECK(world.registry.get<Transform>(world.player).scale == transform.scale);
}

TEST_CASE("A recorded action sequence gives bit-equal camera positions in two runs", "[camera]") {
    const auto record = [] {
        World world(Camera{.follow_damping = 0.15F});
        add_box(world.registry, {3.0F, 1.0F, 3.0F}, {0.5F, 1.0F, 0.5F});
        add_box(world.registry, {-2.0F, 2.5F, 4.0F}, {4.0F, 2.5F, 0.25F});
        world.start(0.3F);
        std::vector<std::uint32_t> out;
        for (int i = 0; i < 360; ++i) {
            ActionState actions = moving(std::sin(static_cast<float>(i) * 0.05F), 0.8F);
            actions.look = Axis2{.x = static_cast<float>((i % 37) - 18),
                                 .y = static_cast<float>((i % 23) - 11)};
            if (i % 90 == 10) {
                actions.jump = {.held = true, .pressed = true, .released = false};
            }
            world.tick(actions);
            const auto view = world.camera->view(1.0F);
            REQUIRE(view.has_value());
            for (const std::uint32_t b : bits(view->position)) {
                out.push_back(b);
            }
            for (const std::uint32_t b : bits(world.feet())) {
                out.push_back(b);
            }
            out.push_back(std::bit_cast<std::uint32_t>(world.camera->yaw()));
            out.push_back(std::bit_cast<std::uint32_t>(world.camera->boom()));
        }
        return out;
    };
    const std::vector<std::uint32_t> first = record();
    const std::vector<std::uint32_t> second = record();
    REQUIRE(first.size() == second.size());
    CHECK(first == second);
}
