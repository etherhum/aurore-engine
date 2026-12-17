#include <aurore/ecs/name.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/simulation/physics_sync.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/physics_eligibility.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "physics_frames.hpp"

using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::Registry;
using aurore::physics::BodyDesc;
using aurore::physics::BodyHandle;
using aurore::physics::BodyTransform;
using aurore::physics::BoxShape;
using aurore::physics::MotionType;
using aurore::physics::PhysicsBackend;
using aurore::physics::SphereShape;
using aurore::simulation::PhysicsSync;
using aurore::world::Collider;
using aurore::world::RigidBody;
using aurore::world::Transform;
using Catch::Matchers::WithinAbs;

namespace {
constexpr float tick = 1.0F / 60.0F;
constexpr float nan_value = std::numeric_limits<float>::quiet_NaN();
constexpr float infinity = std::numeric_limits<float>::infinity();
// Match the backend's isolated-contact tolerance, not exact solver contact bits.
constexpr float resting_tolerance = 0.05F;
constexpr float pose_tolerance = 0.0001F;

Entity add_box(Registry& registry, Vec3 position, MotionType motion = MotionType::Dynamic,
               Vec3 half_extents = Vec3{0.5F}) {
    const auto entity = registry.create();
    registry.emplace<Transform>(entity, Transform{.position = position});
    registry.emplace<RigidBody>(entity, RigidBody{.motion_type = motion});
    registry.emplace<Collider>(entity, Collider{.shape = BoxShape{.half_extents = half_extents}});
    return entity;
}

Entity add_floor(Registry& registry, float x = 0.0F, MotionType motion = MotionType::Static) {
    return add_box(registry, {x, -0.5F, 0.0F}, motion, {2.0F, 0.5F, 2.0F});
}

BoxShape& box_of(Registry& registry, Entity entity) {
    return std::get<BoxShape>(registry.get<Collider>(entity).shape);
}

BodyDesc probe_desc(Vec3 position) {
    BodyDesc desc;
    desc.motion_type = MotionType::Dynamic;
    desc.position = position;
    desc.shape = BoxShape{.half_extents = Vec3{0.5F}};
    return desc;
}

// Runs `quarters` quarter-second frames of fixed ticks (15 ticks each).
void advance(PhysicsSync& sync, int quarters = 12) {
    aurore::test::SyncFrames frames{sync};
    for (int i = 0; i < quarters; ++i) {
        frames.step(0.25F);
    }
}

void advance(PhysicsBackend& backend, int quarters = 12) {
    aurore::test::BackendFrames frames{backend};
    for (int i = 0; i < quarters; ++i) {
        frames.step(0.25F);
    }
}

void check_pose(const Transform& actual, const BodyTransform& expected) {
    CHECK(glm::length(actual.position - expected.position) <= pose_tolerance);
    // Opposite quaternion signs encode the same rotation.
    CHECK(std::min(glm::length(actual.rotation - expected.rotation),
                   glm::length(actual.rotation + expected.rotation)) <= pose_tolerance);
}
} // namespace

TEST_CASE("PhysicsSync dynamic roots read back pose while render scale stays independent",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    add_floor(registry);
    const auto body = add_box(registry, {0.0F, 4.0F, 0.0F});
    // A null Parent is also a root; the independent floor has no Parent component.
    registry.emplace<aurore::world::Parent>(
        body, aurore::world::Parent{.parent = aurore::ecs::kNullEntity});
    SECTION("box dimensions") {}
    SECTION("sphere dimensions") {
        registry.get<Collider>(body).shape = SphereShape{.radius = 0.5F};
    }
    const Vec3 initial_scale{4.0F, 2.0F, 3.0F};
    registry.get<Transform>(body).scale = initial_scale;
    registry.get<Transform>(body).rotation = glm::quat{2.0F, 0.0F, 0.0F, 0.0F};
    // A frame without a tick creates the body; poses are written back by the next tick (as in the
    // editor's Play session), which reads back the normalized rotation.
    sync_frames.step(0.0F);
    sync_frames.step(0.25F);
    CHECK_THAT(glm::length(registry.get<Transform>(body).rotation),
               WithinAbs(1.0F, pose_tolerance));
    CHECK(registry.get<Transform>(body).position.y < 3.9F);
    CHECK(registry.get<Transform>(body).scale == initial_scale);
    advance(sync);
    REQUIRE_THAT(registry.get<Transform>(body).position.y, WithinAbs(0.5F, resting_tolerance));

    const Vec3 edited_scale{30.0F, 0.1F, 8.0F};
    registry.get<Transform>(body).scale = edited_scale;
    advance(sync, 2);
    CHECK_THAT(registry.get<Transform>(body).position.y, WithinAbs(0.5F, resting_tolerance));
    CHECK(registry.get<Transform>(body).scale == edited_scale);

    // Explicit physical resizing recreates at the edited ECS pose; scale alone did not.
    registry.get<Transform>(body).position.y = 4.0F;
    if (auto* box = std::get_if<BoxShape>(&registry.get<Collider>(body).shape)) {
        box->half_extents.y = 1.0F;
    } else {
        std::get<SphereShape>(registry.get<Collider>(body).shape).radius = 1.0F;
    }
    sync_frames.step(0.0F);
    REQUIRE_THAT(registry.get<Transform>(body).position.y, WithinAbs(4.0F, pose_tolerance));
    advance(sync);
    CHECK_THAT(registry.get<Transform>(body).position.y, WithinAbs(1.0F, resting_tolerance));
    CHECK(registry.get<Transform>(body).scale == edited_scale);
}

TEST_CASE("PhysicsSync existing dynamic poses are simulation authoritative",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    auto reference = PhysicsBackend::create();
    aurore::test::BackendFrames reference_frames{*reference};
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    const auto body = add_box(registry, {0.0F, 10.0F, 0.0F});
    const auto reference_body = reference->create_body(probe_desc({0.0F, 10.0F, 0.0F}));
    sync_frames.step(0.25F);
    reference_frames.step(0.25F);
    registry.get<Transform>(body).position = {8.0F, 20.0F, 0.0F};
    registry.get<Transform>(body).rotation =
        glm::angleAxis(glm::radians(90.0F), Vec3{0.0F, 0.0F, 1.0F});
    registry.get<Transform>(body).scale = {2.0F, 3.0F, 4.0F};
    sync_frames.step(tick / 2.0F);
    reference_frames.step(tick / 2.0F);
    // No tick ran, so nothing was written back yet; the next tick discards the ECS edit.
    CHECK(registry.get<Transform>(body).position == Vec3{8.0F, 20.0F, 0.0F});
    sync_frames.step(tick / 2.0F);
    reference_frames.step(tick / 2.0F);
    check_pose(registry.get<Transform>(body), reference->get_transform(reference_body));
    CHECK(registry.get<Transform>(body).scale == Vec3(2.0F, 3.0F, 4.0F));
}

TEST_CASE("PhysicsSync excludes children and removes reparented root colliders",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    aurore::scene_io::Scene scene;
    auto& registry = scene.registry();
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    const auto parent = registry.create();
    const auto child = add_box(registry, {0.0F, 10.0F, 0.0F});
    scene.set_parent(child, parent);
    const auto excluded_floor = add_floor(registry, 36.0F);
    scene.set_parent(excluded_floor, parent);
    advance(sync, 2);
    CHECK_THAT(registry.get<Transform>(child).position.y, WithinAbs(10.0F, pose_tolerance));

    const auto floor = add_floor(registry, 12.0F);
    sync_frames.step(0.0F);
    scene.set_parent(floor, parent);
    const auto excluded_probe = backend->create_body(probe_desc({0.0F, 13.0F, 0.0F}));
    const auto reparented_probe = backend->create_body(probe_desc({12.0F, 3.0F, 0.0F}));
    const auto excluded_floor_probe = backend->create_body(probe_desc({36.0F, 3.0F, 0.0F}));
    advance(sync);
    CHECK(backend->get_transform(excluded_probe).position.y < -10.0F);
    CHECK(backend->get_transform(reparented_probe).position.y < -10.0F);
    CHECK(backend->get_transform(excluded_floor_probe).position.y < -10.0F);
    CHECK_THAT(registry.get<Transform>(child).position.y, WithinAbs(10.0F, pose_tolerance));

    scene.clear_parent(floor);
    registry.get<Transform>(floor).position = {24.0F, 0.5F, 0.0F};
    const auto restored_probe = backend->create_body(probe_desc({24.0F, 3.0F, 0.0F}));
    advance(sync);
    CHECK_THAT(backend->get_transform(restored_probe).position.y,
               WithinAbs(1.5F, resting_tolerance));
}

TEST_CASE("PhysicsSync entity and required-component removal release sleeping contacts",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    const auto floor = add_floor(registry);
    enum class Removal { Entity, Transform, RigidBody, ColliderBox, ColliderSphere };
    Removal removal = Removal::Entity;
    SECTION("entity deletion") {}
    SECTION("Transform removal") {
        removal = Removal::Transform;
    }
    SECTION("RigidBody removal") {
        removal = Removal::RigidBody;
    }
    SECTION("box collider removal") {
        removal = Removal::ColliderBox;
    }
    SECTION("sphere collider removal") {
        removal = Removal::ColliderSphere;
        // A centered probe has the same expected contact height on this sphere.
        registry.get<Collider>(floor).shape = SphereShape{.radius = 2.0F};
        registry.get<Transform>(floor).position.y = -2.0F;
    }
    const auto probe = backend->create_body(probe_desc({0.0F, 3.0F, 0.0F}));
    advance(sync, 20);
    REQUIRE_THAT(backend->get_transform(probe).position.y, WithinAbs(0.5F, resting_tolerance));

    switch (removal) {
    case Removal::Entity:
        registry.destroy(floor);
        break;
    case Removal::Transform:
        registry.remove<Transform>(floor);
        break;
    case Removal::RigidBody:
        registry.remove<RigidBody>(floor);
        break;
    case Removal::ColliderBox:
    case Removal::ColliderSphere:
        registry.remove<Collider>(floor);
        break;
    }
    advance(sync, 6);
    CHECK(backend->get_transform(probe).position.y < -5.0F);
    if (removal != Removal::Entity) {
        // Restore the missing component at a different current ECS pose.
        if (!registry.has<Transform>(floor)) {
            registry.emplace<Transform>(floor);
        }
        if (!registry.has<RigidBody>(floor)) {
            registry.emplace<RigidBody>(floor);
        }
        if (removal == Removal::ColliderSphere) {
            if (!registry.has<Collider>(floor)) {
                registry.emplace<Collider>(floor, Collider{.shape = SphereShape{.radius = 2.0F}});
            }
            registry.get<Transform>(floor).position = {12.0F, -2.0F, 0.0F};
        } else {
            if (!registry.has<Collider>(floor)) {
                registry.emplace<Collider>(
                    floor, Collider{.shape = BoxShape{.half_extents = {2.0F, 0.5F, 2.0F}}});
            }
            registry.get<Transform>(floor).position = {12.0F, -0.5F, 0.0F};
        }
        const auto restored_probe = backend->create_body(probe_desc({12.0F, 3.0F, 0.0F}));
        advance(sync);
        CHECK_THAT(backend->get_transform(restored_probe).position.y,
                   WithinAbs(0.5F, resting_tolerance));
    }
}

TEST_CASE("PhysicsSync recycled generations never inherit an old dynamic association",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    const auto old = add_box(registry, {0.0F, 10.0F, 0.0F});
    sync_frames.step(0.25F);
    registry.destroy(old);
    const auto replacement = registry.create();
    REQUIRE(replacement.index == old.index);
    REQUIRE(replacement.generation != old.generation);
    REQUIRE_FALSE(registry.valid(old));
    registry.emplace<Transform>(
        replacement, Transform{.position = {8.0F, 20.0F, 0.0F}, .scale = {2.0F, 3.0F, 4.0F}});
    bool eligible = false;
    SECTION("ineligible recycled entity is not written back") {}
    SECTION("eligible recycled entity with identical body configuration starts fresh") {
        eligible = true;
        registry.emplace<RigidBody>(replacement, RigidBody{.motion_type = MotionType::Dynamic});
        registry.emplace<Collider>(replacement);
    }
    sync_frames.step(0.25F);
    CHECK_THAT(registry.get<Transform>(replacement).position.x, WithinAbs(8.0F, pose_tolerance));
    if (eligible) {
        CHECK(registry.get<Transform>(replacement).position.y < 19.9F);
        CHECK(registry.get<Transform>(replacement).position.y > 19.0F);
    } else {
        CHECK_THAT(registry.get<Transform>(replacement).position.y,
                   WithinAbs(20.0F, pose_tolerance));
    }
    CHECK(registry.get<Transform>(replacement).scale == Vec3(2.0F, 3.0F, 4.0F));
}

TEST_CASE("PhysicsSync reset precedes same-address registry replacement with repeated identities",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    const auto old = add_floor(registry);
    add_floor(registry, 12.0F, MotionType::Kinematic);
    sync_frames.step(0.0F);
    sync.reset();
    sync.reset();
    registry = Registry{};
    const auto old_location_probe = backend->create_body(probe_desc({0.0F, 3.0F, 0.0F}));
    const auto other_old_probe = backend->create_body(probe_desc({12.0F, 3.0F, 0.0F}));
    // Step the backend alone so an erroneous surviving body cannot be reconciled away.
    advance(*backend);
    CHECK(backend->get_transform(old_location_probe).position.y < -10.0F);
    CHECK(backend->get_transform(other_old_probe).position.y < -10.0F);

    const auto replacement = add_floor(registry, 12.0F);
    REQUIRE(replacement == old);
    const auto new_location_probe = backend->create_body(probe_desc({12.0F, 3.0F, 0.0F}));
    advance(sync);
    CHECK_THAT(backend->get_transform(new_location_probe).position.y,
               WithinAbs(0.5F, resting_tolerance));
}

TEST_CASE("PhysicsSync destruction leaves no colliding body behind", "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    add_floor(registry);
    add_floor(registry, 12.0F, MotionType::Kinematic);
    {
        PhysicsSync sync(registry, *backend);
        aurore::test::SyncFrames sync_frames{sync};
        sync_frames.step(0.0F);
    }
    const auto probe = backend->create_body(probe_desc({0.0F, 3.0F, 0.0F}));
    const auto other_probe = backend->create_body(probe_desc({12.0F, 3.0F, 0.0F}));
    advance(*backend);
    CHECK(backend->get_transform(probe).position.y < -10.0F);
    CHECK(backend->get_transform(other_probe).position.y < -10.0F);
}

TEST_CASE("PhysicsSync valid shapes recover from invalid collider states",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    std::vector<Entity> floors;
    const auto candidate = [&]() {
        const float x = static_cast<float>(floors.size()) * 12.0F;
        const auto floor = add_floor(registry, x);
        floors.push_back(floor);
        return floor;
    };
    SECTION("no collider") {
        registry.remove<Collider>(candidate());
    }
    SECTION("each centre axis must be finite") {
        for (const float invalid : {nan_value, infinity, -infinity}) {
            for (int axis = 0; axis < 3; ++axis) {
                registry.get<Collider>(candidate()).center[axis] = invalid;
            }
        }
    }
    SECTION("each box axis must be finite and strictly positive") {
        for (const float invalid : {0.0F, -1.0F, nan_value, infinity, -infinity}) {
            for (int axis = 0; axis < 3; ++axis) {
                box_of(registry, candidate()).half_extents[axis] = invalid;
            }
        }
    }
    SECTION("sphere radius must be finite and strictly positive") {
        for (const float invalid : {0.0F, -1.0F, nan_value, infinity, -infinity}) {
            const auto floor = candidate();
            registry.get<Collider>(floor).shape = SphereShape{.radius = invalid};
        }
    }
    std::vector<BodyHandle> probes;
    for (const auto floor : floors) {
        const auto position = registry.get<Transform>(floor).position;
        probes.push_back(backend->create_body(probe_desc({position.x, 3.0F, 0.0F})));
    }
    advance(sync);
    for (std::size_t i = 0; i < floors.size(); ++i) {
        CAPTURE(i);
        CHECK(backend->get_transform(probes[i]).position.y < -10.0F);
        registry.remove<Collider>(floors[i]);
        // Alternate corrected shapes to prove that neither kind has precedence.
        if (i % 2 == 0) {
            registry.emplace<Collider>(
                floors[i], Collider{.shape = BoxShape{.half_extents = {2.0F, 0.5F, 2.0F}}});
        } else {
            registry.emplace<Collider>(floors[i], Collider{.shape = SphereShape{.radius = 0.5F}});
        }
        const auto position = registry.get<Transform>(floors[i]).position;
        probes[i] = backend->create_body(probe_desc({position.x, 3.0F, 0.0F}));
    }
    advance(sync);
    for (std::size_t i = 0; i < probes.size(); ++i) {
        CAPTURE(i);
        CHECK_THAT(backend->get_transform(probes[i]).position.y,
                   WithinAbs(0.5F, resting_tolerance));
    }
}

TEST_CASE("PhysicsSync invalidating a mapped pose or collider removes its old contact",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    const auto floor = add_floor(registry);
    sync_frames.step(0.0F);
    SECTION("nonfinite position") {
        registry.get<Transform>(floor).position.x = nan_value;
    }
    SECTION("nonfinite quaternion") {
        registry.get<Transform>(floor).rotation.x = infinity;
    }
    SECTION("zero quaternion") {
        registry.get<Transform>(floor).rotation = glm::quat{0.0F, 0.0F, 0.0F, 0.0F};
    }
    SECTION("mapped collider centre becomes invalid") {
        registry.get<Collider>(floor).center.x = nan_value;
    }
    SECTION("mapped collider becomes invalid") {
        box_of(registry, floor).half_extents.z = -1.0F;
    }
    SECTION("mapped friction becomes invalid") {
        registry.get<RigidBody>(floor).friction = -1.0F;
    }
    SECTION("mapped restitution becomes invalid") {
        registry.get<RigidBody>(floor).restitution = nan_value;
    }
    const auto probe = backend->create_body(probe_desc({0.0F, 3.0F, 0.0F}));
    advance(sync);
    CHECK(backend->get_transform(probe).position.y < -10.0F);
    registry.get<Transform>(floor) = Transform{.position = {12.0F, 0.5F, 0.0F}};
    registry.get<Collider>(floor) = Collider{.shape = BoxShape{.half_extents = {2.0F, 0.5F, 2.0F}}};
    registry.get<RigidBody>(floor) = RigidBody{};
    const auto restored_probe = backend->create_body(probe_desc({12.0F, 3.0F, 0.0F}));
    advance(sync);
    CHECK_THAT(backend->get_transform(restored_probe).position.y,
               WithinAbs(1.5F, resting_tolerance));
}

TEST_CASE("PhysicsSync static edits change contact even when its frame has no tick",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    const auto floor = add_floor(registry);
    sync_frames.step(0.0F);
    const auto old_probe = backend->create_body(probe_desc({0.0F, 3.0F, 0.0F}));
    const auto new_probe = backend->create_body(probe_desc({8.0F, 3.0F, 0.0F}));
    const Transform target{.position = {8.0F, 0.5F, 0.0F},
                           .rotation = {1.0e30F, 0.0F, 0.0F, 0.0F},
                           .scale = {7.0F, 8.0F, 9.0F}};
    registry.get<Transform>(floor) = target;
    sync_frames.step(tick / 2.0F);
    CHECK_THAT(backend->get_transform(new_probe).position.y, WithinAbs(3.0F, pose_tolerance));
    CHECK(registry.get<Transform>(floor).position == target.position);
    CHECK(registry.get<Transform>(floor).rotation == target.rotation);
    // No subsequent sync call can rescue an implementation that delayed driving.
    advance(*backend);
    CHECK(backend->get_transform(old_probe).position.y < -10.0F);
    CHECK_THAT(backend->get_transform(new_probe).position.y, WithinAbs(1.5F, resting_tolerance));
    CHECK(registry.get<Transform>(floor).scale == target.scale);
}

TEST_CASE("PhysicsSync retains the latest no-tick kinematic target and launches its passenger",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    const auto floor = add_floor(registry, 0.0F, MotionType::Kinematic);
    const auto passenger = backend->create_body(probe_desc({0.0F, 3.0F, 0.0F}));
    advance(sync);
    REQUIRE_THAT(backend->get_transform(passenger).position.y, WithinAbs(0.5F, resting_tolerance));
    const auto settled = backend->get_transform(passenger);
    registry.get<Transform>(floor).position.y = -0.1F;
    sync_frames.step(tick / 4.0F);
    CHECK_THAT(backend->get_transform(passenger).position.y,
               WithinAbs(settled.position.y, pose_tolerance));
    CHECK_THAT(registry.get<Transform>(floor).position.y, WithinAbs(-0.1F, pose_tolerance));
    const Transform latest{.position = {0.0F, -0.3F, 0.0F},
                           .rotation = {1.0e30F, 0.0F, 0.0F, 0.0F},
                           .scale = {3.0F, 4.0F, 5.0F}};
    registry.get<Transform>(floor) = latest;
    sync_frames.step(tick / 4.0F);
    CHECK_THAT(backend->get_transform(passenger).position.y,
               WithinAbs(settled.position.y, pose_tolerance));
    CHECK(registry.get<Transform>(floor).position == latest.position);
    CHECK(registry.get<Transform>(floor).rotation == latest.rotation);
    // The backend alone runs the next 8 ticks (half a tick waits in the frames' clock, so a further
    // half tick and 0.125 s of frames would complete 1 + 7).
    for (int tick_index = 0; tick_index < 8; ++tick_index) {
        backend->step_one_tick();
    }
    // The latest target rises 20 cm over one tick; a teleport would not launch this high.
    CHECK(backend->get_transform(passenger).position.y > 1.0F);
    advance(sync, 16);
    CHECK_THAT(backend->get_transform(passenger).position.y, WithinAbs(0.7F, resting_tolerance));
    CHECK(registry.get<Transform>(floor).position == latest.position);
    CHECK(registry.get<Transform>(floor).rotation == latest.rotation);
    CHECK(registry.get<Transform>(floor).scale == latest.scale);
}

TEST_CASE("PhysicsSync body configuration edits recreate at current pose with fresh velocity",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    auto reference = PhysicsBackend::create();
    aurore::test::BackendFrames reference_frames{*reference};
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    const auto body = add_box(registry, {0.0F, 10.0F, 0.0F});
    enum class Edit { Mass, Friction, Restitution, BoxSize, SphereSize, Shape, Static, Kinematic };
    Edit edit = Edit::Mass;
    SECTION("mass") {}
    SECTION("friction") {
        edit = Edit::Friction;
    }
    SECTION("restitution") {
        edit = Edit::Restitution;
    }
    SECTION("box dimensions") {
        edit = Edit::BoxSize;
    }
    SECTION("sphere dimensions") {
        edit = Edit::SphereSize;
        registry.get<Collider>(body).shape = SphereShape{};
    }
    SECTION("shape kind") {
        edit = Edit::Shape;
    }
    SECTION("motion becomes static") {
        edit = Edit::Static;
    }
    SECTION("motion becomes kinematic") {
        edit = Edit::Kinematic;
    }
    sync_frames.step(0.25F);
    REQUIRE(registry.get<Transform>(body).position.y < 9.9F);
    registry.get<Transform>(body).position = {8.0F, 20.0F, 0.0F};
    switch (edit) {
    case Edit::Mass:
        registry.get<RigidBody>(body).mass = 2.0F;
        break;
    case Edit::Friction:
        registry.get<RigidBody>(body).friction = 0.0F;
        break;
    case Edit::Restitution:
        registry.get<RigidBody>(body).restitution = 1.0F;
        break;
    case Edit::BoxSize:
        box_of(registry, body).half_extents.x = 0.75F;
        break;
    case Edit::SphereSize:
        std::get<SphereShape>(registry.get<Collider>(body).shape).radius = 0.75F;
        break;
    case Edit::Shape:
        registry.get<Collider>(body).shape = SphereShape{};
        break;
    case Edit::Static:
        registry.get<RigidBody>(body).motion_type = MotionType::Static;
        break;
    case Edit::Kinematic:
        registry.get<RigidBody>(body).motion_type = MotionType::Kinematic;
        break;
    }
    const auto& rigid_body = registry.get<RigidBody>(body);
    BodyDesc fresh = probe_desc({8.0F, 20.0F, 0.0F});
    fresh.motion_type = rigid_body.motion_type;
    fresh.mass = rigid_body.mass;
    fresh.friction = rigid_body.friction;
    fresh.restitution = rigid_body.restitution;
    fresh.shape = registry.get<Collider>(body).shape;
    const auto reference_body = reference->create_body(fresh);
    sync_frames.step(0.0F);
    check_pose(registry.get<Transform>(body), reference->get_transform(reference_body));
    sync_frames.step(0.125F);
    reference_frames.step(0.125F);
    check_pose(registry.get<Transform>(body), reference->get_transform(reference_body));
}

TEST_CASE("PhysicsSync restored dynamic eligibility starts without its old falling velocity",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    auto reference = PhysicsBackend::create();
    aurore::test::BackendFrames reference_frames{*reference};
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    const auto body = add_box(registry, {0.0F, 10.0F, 0.0F});
    sync_frames.step(0.25F);
    REQUIRE(registry.get<Transform>(body).position.y < 9.9F);
    enum class Missing { Transform, RigidBody, Collider, ValidMass };
    Missing missing = Missing::Transform;
    SECTION("Transform restored") {
        registry.remove<Transform>(body);
    }
    SECTION("RigidBody restored") {
        missing = Missing::RigidBody;
        registry.remove<RigidBody>(body);
    }
    SECTION("collider restored") {
        missing = Missing::Collider;
        registry.remove<Collider>(body);
    }
    SECTION("dynamic mass corrected") {
        missing = Missing::ValidMass;
        registry.get<RigidBody>(body).mass = 0.0F;
    }
    sync_frames.step(0.0F);
    switch (missing) {
    case Missing::Transform:
        registry.emplace<Transform>(body);
        break;
    case Missing::RigidBody:
        registry.emplace<RigidBody>(body, RigidBody{.motion_type = MotionType::Dynamic});
        break;
    case Missing::Collider:
        registry.emplace<Collider>(body);
        break;
    case Missing::ValidMass:
        registry.get<RigidBody>(body).mass = 1.0F;
        break;
    }
    registry.get<Transform>(body).position = {8.0F, 20.0F, 0.0F};
    const auto fresh = reference->create_body(probe_desc({8.0F, 20.0F, 0.0F}));
    sync_frames.step(0.125F);
    reference_frames.step(0.125F);
    check_pose(registry.get<Transform>(body), reference->get_transform(fresh));
}

TEST_CASE("PhysicsSync excludes invalid material and dynamic mass boundaries until corrected",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    std::vector<Entity> invalid_entities;
    const auto candidate = [&]() {
        const auto body =
            add_box(registry, {static_cast<float>(invalid_entities.size()) * 8.0F, 10.0F, 0.0F});
        invalid_entities.push_back(body);
        return body;
    };
    SECTION("dynamic mass must be finite and positive") {
        for (const float value : {0.0F, -1.0F, nan_value, infinity, -infinity}) {
            registry.get<RigidBody>(candidate()).mass = value;
        }
    }
    SECTION("friction must be finite and nonnegative") {
        for (const float value : {-1.0F, nan_value, infinity, -infinity}) {
            registry.get<RigidBody>(candidate()).friction = value;
        }
    }
    SECTION("restitution must be finite and within its inclusive bounds") {
        for (const float value : {-0.0001F, 1.0001F, nan_value, infinity, -infinity}) {
            registry.get<RigidBody>(candidate()).restitution = value;
        }
    }
    advance(sync, 2);
    for (const auto body : invalid_entities) {
        CAPTURE(body.index);
        CHECK_THAT(registry.get<Transform>(body).position.y, WithinAbs(10.0F, pose_tolerance));
        registry.get<RigidBody>(body) = RigidBody{.motion_type = MotionType::Dynamic,
                                                  .mass = 2.0F,
                                                  .friction = 0.0F,
                                                  .restitution = 1.0F};
    }
    sync_frames.step(0.25F);
    for (const auto body : invalid_entities) {
        CAPTURE(body.index);
        CHECK(registry.get<Transform>(body).position.y < 9.9F);
        CHECK(registry.get<Transform>(body).position.y > 9.0F);
    }
}

TEST_CASE("PhysicsSync ignores unused mass for static and kinematic contact bodies",
          "[physics][physics_sync]") {
    MotionType motion = MotionType::Static;
    SECTION("static") {}
    SECTION("kinematic") {
        motion = MotionType::Kinematic;
    }
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    constexpr std::array masses{0.0F, -1.0F, nan_value, infinity, -infinity};
    std::array<BodyHandle, masses.size()> probes{};
    for (std::size_t i = 0; i < masses.size(); ++i) {
        const float x = static_cast<float>(i) * 12.0F;
        const auto floor = add_floor(registry, x, motion);
        registry.get<RigidBody>(floor).mass = masses[i];
        probes[i] = backend->create_body(probe_desc({x, 3.0F, 0.0F}));
    }
    advance(sync);
    for (std::size_t i = 0; i < masses.size(); ++i) {
        CAPTURE(masses[i]);
        CHECK_THAT(backend->get_transform(probes[i]).position.y,
                   WithinAbs(0.5F, resting_tolerance));
    }
}

TEST_CASE("PhysicsSync accepts finite nonzero quaternion norms across float magnitudes",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    constexpr std::array magnitudes{2.0F, 1.0e30F, 1.0e-30F};
    std::array<Entity, magnitudes.size()> bodies{};
    const auto expected_rotation = glm::angleAxis(glm::radians(90.0F), Vec3{0.0F, 1.0F, 0.0F});
    for (std::size_t i = 0; i < magnitudes.size(); ++i) {
        bodies[i] = add_box(registry, {static_cast<float>(i) * 8.0F, 10.0F, 0.0F});
        registry.get<Transform>(bodies[i]).rotation = expected_rotation * magnitudes[i];
    }
    // One tick writes back the normalized rotation (free fall adds no spin) and a fallen position.
    sync_frames.step(tick);
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        CAPTURE(magnitudes[i]);
        const auto& transform = registry.get<Transform>(bodies[i]);
        CHECK(std::min(glm::length(transform.rotation - expected_rotation),
                       glm::length(transform.rotation + expected_rotation)) <= pose_tolerance);
        CHECK(transform.position.x == static_cast<float>(i) * 8.0F);
        CHECK(transform.position.y < 10.0F);
    }
    sync_frames.step(0.25F);
    for (const auto body : bodies) {
        CHECK(registry.get<Transform>(body).position.y < 9.9F);
    }
}

TEST_CASE("PhysicsSync rejects invalid frame time before creating removing driving or writing back",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    const auto driven_floor = add_floor(registry);
    const auto removed_floor = add_floor(registry, 16.0F);
    const auto dynamic = add_box(registry, {40.0F, 10.0F, 0.0F});
    sync_frames.step(0.0F);
    registry.get<Transform>(driven_floor).position.x = 8.0F;
    registry.remove<Collider>(removed_floor);
    add_floor(registry, 24.0F);
    registry.get<Transform>(dynamic).position.y = 20.0F;
    std::array<BodyHandle, 4> probes{};
    constexpr std::array positions{0.0F, 8.0F, 16.0F, 24.0F};
    for (std::size_t i = 0; i < probes.size(); ++i) {
        probes[i] = backend->create_body(probe_desc({positions[i], 3.0F, 0.0F}));
    }
    for (const float invalid : {-0.01F, nan_value, infinity, -infinity}) {
        CAPTURE(invalid);
        REQUIRE_THROWS_AS(sync_frames.step(invalid), std::invalid_argument);
        CHECK_THAT(registry.get<Transform>(dynamic).position.y, WithinAbs(20.0F, pose_tolerance));
    }
    advance(*backend);
    CHECK_THAT(backend->get_transform(probes[0]).position.y, WithinAbs(0.5F, resting_tolerance));
    CHECK(backend->get_transform(probes[1]).position.y < -10.0F);
    CHECK_THAT(backend->get_transform(probes[2]).position.y, WithinAbs(0.5F, resting_tolerance));
    CHECK(backend->get_transform(probes[3]).position.y < -10.0F);
}

TEST_CASE("PhysicsSync places the collider at its centre and recreates the body when it changes",
          "[physics][physics_sync]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    add_floor(registry); // its top face is at y = 0
    const auto body = add_box(registry, {0.0F, 4.0F, 0.0F});
    registry.get<Collider>(body).center = {0.0F, 0.5F, 0.0F};
    advance(sync);
    // The collider rests on the floor with its centre 0.5 m above it, so the entity origin
    // (the pose that is written back) is at the floor.
    CHECK_THAT(registry.get<Transform>(body).position.y, WithinAbs(0.0F, resting_tolerance));

    // Editing the centre recreates the body at the edited ECS pose.
    registry.get<Transform>(body).position.y = 4.0F;
    registry.get<Collider>(body).center = {0.0F, -0.25F, 0.0F};
    sync_frames.step(0.0F);
    REQUIRE_THAT(registry.get<Transform>(body).position.y, WithinAbs(4.0F, pose_tolerance));
    advance(sync);
    CHECK_THAT(registry.get<Transform>(body).position.y, WithinAbs(0.75F, resting_tolerance));
}

// 0026:T002a (spec R7, ADR-0025 section 2): a scene file with authored physics, loaded through
// Scene::load, drives the existing synchronization rules to exactly the eligible bodies.
TEST_CASE("PhysicsSync simulates a loaded scene's authored bodies and only those",
          "[physics][physics_sync][scene]") {
    const auto transform = [](float x, float y) {
        return nlohmann::json{{"position", {x, y, 0.0F}},
                              {"rotation", {1.0F, 0.0F, 0.0F, 0.0F}},
                              {"scale", {1.0F, 1.0F, 1.0F}}};
    };
    const auto entity = [&](int id, const nlohmann::json& parent, const char* name, float x,
                            float y, nlohmann::json physics) {
        physics["Transform"] = transform(x, y);
        physics["Name"] = name;
        return nlohmann::json{{"id", id}, {"parent_ref", parent}, {"components", physics}};
    };
    const nlohmann::json dynamic_body = {{"motion_type", "dynamic"}, {"mass", 2}};
    const nlohmann::json file = {
        {"version", 1},
        {"entities",
         nlohmann::json::array({
             entity(0, nullptr, "Floor", 0.0F, -0.5F,
                    {{"RigidBody", {{"motion_type", "static"}}},
                     {"Collider", {{"shape", "box"}, {"half_extents", {4, 0.5, 2}}}}}),
             // The box's centre sits 0.5 m above its origin, so the origin rests on the floor.
             entity(1, nullptr, "Crate", -2.0F, 4.0F,
                    {{"RigidBody", dynamic_body},
                     {"Collider",
                      {{"shape", "box"},
                       {"center", {0, 0.5, 0}},
                       {"half_extents", {0.5, 0.5, 0.5}}}}}),
             entity(2, nullptr, "Ball", 2.0F, 3.0F,
                    {{"RigidBody", dynamic_body},
                     {"Collider", {{"shape", "sphere"}, {"radius", 0.25}}}}),
             // Ineligible: a child (ADR-0013), and a body whose collider was unusable and dropped.
             entity(3, 1, "Child", 0.0F, 2.0F,
                    {{"RigidBody", dynamic_body}, {"Collider", {{"shape", "sphere"}}}}),
             entity(4, nullptr, "Broken", 0.0F, 6.0F,
                    {{"RigidBody", dynamic_body},
                     {"Collider", {{"shape", "sphere"}, {"radius", -1}}}}),
             entity(5, nullptr, "No physics", 0.0F, 7.0F, nlohmann::json::object()),
         })},
    };
    const auto path = std::filesystem::temp_directory_path() / "aurore_physics_sync_loaded.json";
    {
        std::ofstream out(path);
        out << file.dump(2);
    }
    aurore::scene_io::Scene scene;
    REQUIRE(scene.load(path));
    std::filesystem::remove(path);

    Registry& registry = scene.registry();
    std::unordered_map<std::string, Entity> by_name;
    for (auto [e, name] : aurore::ecs::View<aurore::ecs::Name>(registry)) {
        by_name.emplace(name.value, e);
    }
    REQUIRE(by_name.size() == 6);
    const Entity crate = by_name.at("Crate");
    const Entity ball = by_name.at("Ball");
    const Entity child = by_name.at("Child");
    const Entity broken = by_name.at("Broken");
    const Entity no_physics = by_name.at("No physics");
    REQUIRE(registry.has<Collider>(crate));
    CHECK(registry.get<Collider>(crate).center == Vec3{0.0F, 0.5F, 0.0F});
    REQUIRE_FALSE(registry.has<Collider>(broken)); // the unusable collider was dropped on load
    CHECK(aurore::world::classify_physics_body(registry, child).error() ==
          aurore::world::PhysicsIneligibility::HasParent);
    CHECK(aurore::world::classify_physics_body(registry, broken).error() ==
          aurore::world::PhysicsIneligibility::MissingCollider);
    CHECK(aurore::world::classify_physics_body(registry, no_physics).error() ==
          aurore::world::PhysicsIneligibility::MissingRigidBody);

    auto backend = PhysicsBackend::create();
    PhysicsSync sync(registry, *backend);
    aurore::test::SyncFrames sync_frames{sync};
    sync_frames.step(0.25F);
    CHECK(registry.get<Transform>(crate).position.y < 4.0F); // falling
    CHECK(registry.get<Transform>(ball).position.y < 3.0F);
    advance(sync, 16);

    CHECK_THAT(registry.get<Transform>(crate).position.y, WithinAbs(0.0F, resting_tolerance));
    CHECK_THAT(registry.get<Transform>(crate).position.x, WithinAbs(-2.0F, resting_tolerance));
    CHECK_THAT(registry.get<Transform>(ball).position.y, WithinAbs(0.25F, resting_tolerance));
    CHECK_THAT(registry.get<Transform>(ball).position.x, WithinAbs(2.0F, resting_tolerance));
    // The static floor and every ineligible entity keep their authored poses.
    CHECK(registry.get<Transform>(by_name.at("Floor")).position.y == -0.5F);
    CHECK(registry.get<Transform>(child).position.y == 2.0F);
    CHECK(registry.get<Transform>(broken).position.y == 6.0F);
    CHECK(registry.get<Transform>(no_physics).position.y == 7.0F);
}
TEST_CASE("PhysicsSync simulates identical authored worlds to identical poses bit for bit",
          "[physics][physics_sync][simulation]") {
    // Two independent owners over the same authoring and the same frame deltas: the moved
    // module must stay a deterministic function of its inputs (ADR-0026 section 8).
    const auto author = [](Registry& registry) {
        std::vector<Entity> movers;
        movers.reserve(5);
        add_floor(registry);
        for (int i = 0; i < 4; ++i) {
            const float offset = static_cast<float>(i);
            const auto box = add_box(registry, {0.3F * offset, 1.0F + (1.1F * offset), 0.1F});
            registry.get<Transform>(box).rotation =
                glm::angleAxis(glm::radians(17.0F * offset), Vec3{0.0F, 0.0F, 1.0F});
            movers.push_back(box);
        }
        const auto ball = add_box(registry, {-0.4F, 6.0F, 0.2F});
        registry.get<Collider>(ball) =
            Collider{.center = Vec3{0.0F, 0.1F, 0.0F}, .shape = SphereShape{.radius = 0.4F}};
        movers.push_back(ball);
        return movers;
    };
    const std::array deltas{tick, 0.25F, 0.007F, tick * 2.5F, 0.0F, 0.031F};

    auto first_backend = PhysicsBackend::create();
    auto second_backend = PhysicsBackend::create();
    Registry first;
    Registry second;
    const auto first_movers = author(first);
    const auto second_movers = author(second);
    PhysicsSync first_sync(first, *first_backend);
    aurore::test::SyncFrames first_sync_frames{first_sync};
    PhysicsSync second_sync(second, *second_backend);
    aurore::test::SyncFrames second_sync_frames{second_sync};
    for (int frame = 0; frame < 120; ++frame) {
        const float delta = deltas.at(static_cast<std::size_t>(frame) % deltas.size());
        first_sync_frames.step(delta);
        second_sync_frames.step(delta);
    }

    REQUIRE(first_movers.size() == second_movers.size());
    for (std::size_t i = 0; i < first_movers.size(); ++i) {
        const auto& a = first.get<Transform>(first_movers[i]);
        const auto& b = second.get<Transform>(second_movers[i]);
        for (int axis = 0; axis < 3; ++axis) {
            CHECK(std::bit_cast<std::uint32_t>(a.position[axis]) ==
                  std::bit_cast<std::uint32_t>(b.position[axis]));
        }
        for (int axis = 0; axis < 4; ++axis) {
            CHECK(std::bit_cast<std::uint32_t>(a.rotation[axis]) ==
                  std::bit_cast<std::uint32_t>(b.rotation[axis]));
        }
    }
    // The run actually simulated: the bodies fell from their authored heights.
    CHECK(first.get<Transform>(first_movers.back()).position.y < 5.0F);
}

TEST_CASE("PhysicsSync at the backend body capacity throws without leaking and then recovers",
          "[physics][physics_sync][simulation]") {
    // The backend holds at most 1024 bodies (ADR-0026 section 7). One more eligible entity
    // makes the reconciling step throw; every body that was created stays owned, nothing is
    // stepped, and freeing one slot lets the next step create the missing body.
    constexpr int capacity = 1024;
    constexpr int row_length = 32;
    auto backend = PhysicsBackend::create();
    Registry registry;
    std::vector<Entity> entities;
    entities.reserve(static_cast<std::size_t>(capacity) + 1U);
    for (int i = 0; i <= capacity; ++i) {
        const int column = i % row_length;
        const int row = i / row_length;
        const Vec3 position{static_cast<float>(column) * 2.0F, 0.0F,
                            static_cast<float>(row) * 2.0F};
        entities.push_back(add_box(registry, position, MotionType::Static));
    }
    {
        PhysicsSync sync(registry, *backend);
        aurore::test::SyncFrames sync_frames{sync};
        CHECK_THROWS_AS(sync_frames.step(0.0F), std::runtime_error);
        CHECK_THROWS_AS(backend->create_body(probe_desc({0.0F, 100.0F, 0.0F})), std::runtime_error);

        registry.destroy(entities.front());
        sync_frames.step(0.0F);
        CHECK_THROWS_AS(backend->create_body(probe_desc({0.0F, 100.0F, 0.0F})), std::runtime_error);
    }
    // Destroying the owner released every slot it held.
    std::vector<BodyHandle> probes;
    probes.reserve(static_cast<std::size_t>(capacity));
    for (int i = 0; i < capacity; ++i) {
        probes.push_back(
            backend->create_body(probe_desc({0.0F, 100.0F + static_cast<float>(i), 0.0F})));
    }
    CHECK(probes.size() == static_cast<std::size_t>(capacity));
    for (const auto probe : probes) {
        backend->destroy_body(probe);
    }
}

// 0030:T001a (ADR-0027 section 5): a clock's frames are the same ticks as explicit tick() calls;
// reconcile() applies edits without one.
TEST_CASE("PhysicsSync tick-by-tick simulation matches clock frames bit for bit",
          "[physics][physics_sync][tick_clock]") {
    auto backend = PhysicsBackend::create();
    auto reference_backend = PhysicsBackend::create();
    Registry registry;
    Registry reference_registry;
    add_floor(registry);
    add_floor(reference_registry);
    const auto box = add_box(registry, {0.0F, 3.0F, 0.0F});
    const auto reference_box = add_box(reference_registry, {0.0F, 3.0F, 0.0F});
    PhysicsSync sync(registry, *backend);
    PhysicsSync reference(reference_registry, *reference_backend);
    aurore::test::SyncFrames reference_frames{reference};

    for (int frame = 0; frame < 12; ++frame) {
        reference_frames.step(0.25F);
        for (int tick_index = 0; tick_index < 15; ++tick_index) {
            sync.tick();
        }
        const auto& actual = registry.get<Transform>(box);
        const auto& expected = reference_registry.get<Transform>(reference_box);
        CHECK(actual.position == expected.position);
        CHECK(actual.rotation == expected.rotation);
    }
    CHECK_THAT(registry.get<Transform>(box).position.y, WithinAbs(0.5F, resting_tolerance));
}

TEST_CASE("PhysicsSync reconcile applies edits and creates bodies without a tick",
          "[physics][physics_sync][tick_clock]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    PhysicsSync sync(registry, *backend);
    const auto floor = add_floor(registry);
    const auto box = add_box(registry, {8.0F, 3.0F, 0.0F});
    sync.reconcile();
    // The dynamic box exists but has not moved: no tick ran.
    CHECK(registry.get<Transform>(box).position == Vec3{8.0F, 3.0F, 0.0F});

    // The static floor moves under the box immediately; the next ticks land the box on it.
    registry.get<Transform>(floor).position = Vec3{8.0F, -0.5F, 0.0F};
    sync.reconcile();
    CHECK(registry.get<Transform>(box).position == Vec3{8.0F, 3.0F, 0.0F});
    // Proof that reconcile() alone moved the floor: a probe advanced by the backend only (no
    // further sync call) lands on it at its new place.
    const auto probe = backend->create_body(probe_desc({8.5F, 6.0F, 0.0F}));
    for (int tick_index = 0; tick_index < 180; ++tick_index) {
        backend->step_one_tick();
    }
    CHECK_THAT(backend->get_transform(probe).position.y, WithinAbs(0.5F, resting_tolerance));
    backend->destroy_body(probe);
    for (int tick_index = 0; tick_index < 180; ++tick_index) {
        sync.tick();
    }
    CHECK_THAT(registry.get<Transform>(box).position.y, WithinAbs(0.5F, resting_tolerance));
}
