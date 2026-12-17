// Tree collision in Play (ADR-0037 section 6, 0038:T004a): the trunk body rule of
// world::tree_trunk_bodies and the static trunk bodies PhysicsSync creates from it, against the
// real Jolt backend. Grass and the other plant types never collide.
#include <aurore/core/math.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>
#include <aurore/simulation/physics_sync.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <initializer_list>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::Registry;
using aurore::physics::BodyDesc;
using aurore::physics::BodyHandle;
using aurore::physics::BoxShape;
using aurore::physics::CharacterDesc;
using aurore::physics::CharacterHandle;
using aurore::physics::GroundState;
using aurore::physics::MotionType;
using aurore::physics::PhysicsBackend;
using aurore::physics::SphereCast;
using aurore::physics::SphereShape;
using aurore::simulation::PhysicsSync;
using aurore::world::Collider;
using aurore::world::PlantInstance;
using aurore::world::PlantType;
using aurore::world::RigidBody;
using aurore::world::Transform;
using aurore::world::tree_trunk_bodies;
using aurore::world::tree_trunk_body;
using aurore::world::Vegetation;
using Catch::Matchers::WithinAbs;

namespace {

constexpr float kTick = 1.0F / 60.0F;
constexpr float kTolerance = 1.0e-5F;
// Collide-and-slide keeps a small padding off surfaces (test_physics_character.cpp).
constexpr float kContactTolerance = 0.05F;

PlantType fern_type() {
    PlantType fern;
    fern.name = "fern";
    return fern;
}

// A tree whose trunk is a 0.5 m square box 2 m tall standing on the plant's base.
PlantType tree_type() {
    PlantType tree;
    tree.name = "tree";
    tree.tree = true;
    tree.trunk = Collider{.center = {0.0F, 1.0F, 0.0F},
                          .shape = BoxShape{.half_extents = {0.25F, 1.0F, 0.25F}}};
    return tree;
}

PlantInstance plant(std::uint32_t type, Vec3 position, float yaw = 0.0F, float scale = 1.0F) {
    return PlantInstance{.plant_type = type,
                         .position = {position.x, position.y, position.z},
                         .yaw = yaw,
                         .scale = scale};
}

Entity add_vegetation(Registry& registry, Vegetation vegetation) {
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity, Transform{});
    registry.emplace<Vegetation>(entity, std::move(vegetation));
    return entity;
}

// A 40 m square static floor whose top is y = 0, as an authored entity body.
void add_floor(Registry& registry) {
    const Entity floor = registry.create();
    registry.emplace<Transform>(floor, Transform{.position = {0.0F, -0.5F, 0.0F}});
    registry.emplace<RigidBody>(floor, RigidBody{.motion_type = MotionType::Static});
    registry.emplace<Collider>(floor,
                               Collider{.shape = BoxShape{.half_extents = {20.0F, 0.5F, 20.0F}}});
}

// Walks a character along `horizontal` for `ticks` ticks of the sync (the movement rule of
// test_physics_character.cpp: gravity off the ground keeps the floor contact).
void walk(PhysicsSync& sync, PhysicsBackend& backend, CharacterHandle character, Vec3 horizontal,
          int ticks) {
    for (int i = 0; i < ticks; ++i) {
        const auto state = backend.get_character_state(character);
        float vertical = state.ground == GroundState::OnGround ? 0.0F : state.velocity.y;
        vertical -= aurore::physics::kGravityMetersPerSecondSquared * kTick;
        backend.set_character_velocity(character, {horizontal.x, vertical, horizontal.z});
        sync.tick();
    }
}

// Whether a small sphere swept along +x at 1 m above the floor from `origin` touches a body.
bool hits_along_x(const PhysicsBackend& backend, Vec3 origin, float distance) {
    return backend
        .cast_sphere(SphereCast{.origin = origin,
                                .direction = {1.0F, 0.0F, 0.0F},
                                .max_distance = distance,
                                .radius = 0.1F})
        .has_value();
}

} // namespace

TEST_CASE("A tree's trunk body is placed, turned and scaled like the drawn plant",
          "[vegetation][physics][tree_collision]") {
    PlantType tree = tree_type();
    tree.trunk = Collider{.center = {0.2F, 1.5F, -0.1F},
                          .shape = BoxShape{.half_extents = {0.3F, 1.5F, 0.4F}}};
    const PlantInstance instance = plant(0, {4.0F, 2.0F, -3.0F}, 0.7F, 1.5F);

    const BodyDesc body = tree_trunk_body(tree, instance);
    CHECK(body.motion_type == MotionType::Static);
    CHECK(body.position == Vec3{4.0F, 2.0F, -3.0F});
    const auto& box = std::get<BoxShape>(body.shape);
    CHECK_THAT(box.half_extents.x, WithinAbs(0.45F, kTolerance));
    CHECK_THAT(box.half_extents.y, WithinAbs(2.25F, kTolerance));
    CHECK_THAT(box.half_extents.z, WithinAbs(0.6F, kTolerance));

    // The trunk's centre and axes in the world agree with the drawn plant's model matrix.
    const aurore::scene_renderer::VegetationInstance drawn{
        .plant_type = 0, .position = {4.0F, 2.0F, -3.0F}, .yaw = 0.7F, .scale = 1.5F};
    const auto model =
        aurore::scene_renderer::vegetation_instance_model(drawn, aurore::core::Mat4{1.0F});
    const Vec3 drawn_centre = Vec3(model * glm::vec4(tree.trunk.center, 1.0F));
    const Vec3 body_centre = body.position + (body.rotation * body.shape_offset);
    CHECK(glm::length(body_centre - drawn_centre) < kTolerance);
    const Vec3 drawn_x = Vec3(model * glm::vec4(1.0F, 0.0F, 0.0F, 0.0F)) / 1.5F;
    CHECK(glm::length((body.rotation * Vec3{1.0F, 0.0F, 0.0F}) - drawn_x) < kTolerance);

    // A sphere trunk scales its radius.
    tree.trunk = Collider{.center = {0.0F, 0.5F, 0.0F}, .shape = SphereShape{.radius = 0.4F}};
    const BodyDesc sphere = tree_trunk_body(tree, plant(0, {0.0F, 0.0F, 0.0F}, 0.0F, 2.0F));
    CHECK_THAT(std::get<SphereShape>(sphere.shape).radius, WithinAbs(0.8F, kTolerance));
    CHECK_THAT(sphere.shape_offset.y, WithinAbs(1.0F, kTolerance));
}

TEST_CASE("Only the stored instances of tree types of the scene's valid vegetation collide",
          "[vegetation][physics][tree_collision]") {
    Registry registry;
    CHECK(tree_trunk_bodies(registry).empty()); // no vegetation

    Vegetation vegetation;
    vegetation.plant_types = {fern_type(), tree_type()};
    vegetation.instances = {plant(0, {0.0F, 0.0F, 0.0F}), plant(1, {5.0F, 1.0F, 0.0F}),
                            plant(0, {1.0F, 0.0F, 1.0F}), plant(1, {-5.0F, 2.0F, 3.0F})};
    const Entity entity = add_vegetation(registry, vegetation);

    const std::vector<BodyDesc> bodies = tree_trunk_bodies(registry);
    REQUIRE(bodies.size() == 2);
    CHECK(bodies[0].position == Vec3{5.0F, 1.0F, 0.0F}); // instance order
    CHECK(bodies[1].position == Vec3{-5.0F, 2.0F, 3.0F});

    // A second vegetation is not the scene's (world::choose_vegetation): its trees do not collide.
    Vegetation other;
    other.plant_types = {tree_type()};
    other.instances = {plant(0, {9.0F, 0.0F, 9.0F})};
    static_cast<void>(add_vegetation(registry, other));
    CHECK(tree_trunk_bodies(registry).size() == 2);

    // Unticking the tree flag removes its trunks.
    registry.get<Vegetation>(entity).plant_types[1].tree = false;
    CHECK(tree_trunk_bodies(registry).empty());
    registry.get<Vegetation>(entity).plant_types[1].tree = true;

    // Invalid data collides nowhere rather than in part.
    registry.get<Vegetation>(entity).instances.push_back(plant(7, {0.0F, 0.0F, 0.0F}));
    CHECK(tree_trunk_bodies(registry).empty());
    registry.get<Vegetation>(entity).instances.pop_back();
    registry.get<Vegetation>(entity).plant_types[1].trunk.shape =
        BoxShape{.half_extents = {0.0F, 1.0F, 1.0F}};
    CHECK(tree_trunk_bodies(registry).empty());
}

TEST_CASE("The character stops at a tree trunk and walks through the other plants",
          "[vegetation][physics][tree_collision][simulation]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    add_floor(registry);
    Vegetation vegetation;
    vegetation.plant_types = {fern_type(), tree_type()};
    // A tree ahead of the first character, a fern ahead of the second.
    vegetation.instances = {plant(1, {3.0F, 0.0F, 0.0F}), plant(0, {3.0F, 0.0F, 6.0F})};
    const Entity entity = add_vegetation(registry, std::move(vegetation));

    PhysicsSync sync(registry, *backend);
    sync.reconcile();
    CHECK(sync.create_tree_trunks() == 1);
    CHECK(sync.tree_trunks().size() == 1);

    const CharacterHandle blocked =
        backend->create_character(CharacterDesc{.position = {0.0F, 0.0F, 0.0F}});
    const CharacterHandle unblocked =
        backend->create_character(CharacterDesc{.position = {0.0F, 0.0F, 6.0F}});
    // Two seconds at 3 m/s, both lanes at once.
    for (int i = 0; i < 120; ++i) {
        for (const CharacterHandle character : {blocked, unblocked}) {
            const auto state = backend->get_character_state(character);
            float vertical = state.ground == GroundState::OnGround ? 0.0F : state.velocity.y;
            vertical -= aurore::physics::kGravityMetersPerSecondSquared * kTick;
            backend->set_character_velocity(character, {3.0F, vertical, 0.0F});
        }
        sync.tick();
    }
    const float radius = CharacterDesc{}.radius;
    const float stop_x = 3.0F - 0.25F - radius;
    const auto stopped = backend->get_character_state(blocked);
    CHECK(stopped.position.x <= stop_x + 0.001F);
    CHECK(stopped.position.x >= stop_x - kContactTolerance);
    CHECK(stopped.ground == GroundState::OnGround);
    const auto walked = backend->get_character_state(unblocked);
    CHECK(walked.position.x > 5.0F); // through the fern
    CHECK(walked.ground == GroundState::OnGround);

    // The trunks are made once: removing the vegetation in Play does not remove them.
    registry.remove<Vegetation>(entity);
    walk(sync, *backend, blocked, {3.0F, 0.0F, 0.0F}, 30);
    CHECK(sync.tree_trunks().size() == 1);
    CHECK(backend->get_character_state(blocked).position.x <= stop_x + 0.001F);
    backend->destroy_character(blocked);
    backend->destroy_character(unblocked);
}

TEST_CASE("Tree trunks are replaced by a second creation and removed by reset",
          "[vegetation][physics][tree_collision][simulation]") {
    auto backend = PhysicsBackend::create();
    Registry registry;
    Vegetation vegetation;
    vegetation.plant_types = {tree_type()};
    vegetation.instances = {plant(0, {3.0F, 0.0F, 0.0F}), plant(0, {3.0F, 0.0F, 4.0F})};
    static_cast<void>(add_vegetation(registry, std::move(vegetation)));
    const Vec3 probe{0.0F, 1.0F, 0.0F};

    PhysicsSync sync(registry, *backend);
    CHECK_FALSE(hits_along_x(*backend, probe, 10.0F));
    CHECK(sync.create_tree_trunks() == 2);
    CHECK(hits_along_x(*backend, probe, 10.0F));
    const auto hit = backend->cast_sphere(SphereCast{
        .origin = probe, .direction = {1.0F, 0.0F, 0.0F}, .max_distance = 10.0F, .radius = 0.1F});
    REQUIRE(hit.has_value());
    CHECK_THAT(hit->distance, WithinAbs(3.0F - 0.25F - 0.1F, 0.01F));

    // Creating again replaces the trunks rather than adding a second set.
    CHECK(sync.create_tree_trunks() == 2);
    CHECK(sync.tree_trunks().size() == 2);
    sync.reset();
    CHECK(sync.tree_trunks().empty());
    CHECK_FALSE(hits_along_x(*backend, probe, 10.0F));
    CHECK_FALSE(hits_along_x(*backend, probe + Vec3{0.0F, 0.0F, 4.0F}, 10.0F));
}

TEST_CASE("A backend failure while creating tree trunks leaves none behind",
          "[vegetation][physics][tree_collision][simulation]") {
    // The backend holds at most 1024 bodies (ADR-0026 section 7). With 1022 taken, three trunks do
    // not fit: the creation throws, the two created are destroyed, and both slots are free again.
    constexpr std::size_t kCapacity = 1024;
    auto backend = PhysicsBackend::create();
    std::vector<BodyHandle> taken;
    for (std::size_t i = 0; i + 2 < kCapacity; ++i) {
        const std::size_t column = i % 32U;
        const std::size_t row = i / 32U;
        BodyDesc desc;
        desc.position = {static_cast<float>(column) * 2.0F, 50.0F, static_cast<float>(row) * 2.0F};
        taken.push_back(backend->create_body(desc));
    }
    Registry registry;
    Vegetation vegetation;
    vegetation.plant_types = {tree_type()};
    vegetation.instances = {plant(0, {0.0F, 0.0F, 0.0F}), plant(0, {2.0F, 0.0F, 0.0F}),
                            plant(0, {4.0F, 0.0F, 0.0F})};
    static_cast<void>(add_vegetation(registry, std::move(vegetation)));
    {
        PhysicsSync sync(registry, *backend);
        CHECK_THROWS_AS(sync.create_tree_trunks(), std::runtime_error);
        CHECK(sync.tree_trunks().empty());
    }
    BodyDesc probe;
    probe.position = {0.0F, 80.0F, 0.0F};
    const BodyHandle first = backend->create_body(probe);
    probe.position.x = 2.0F;
    const BodyHandle second = backend->create_body(probe);
    backend->destroy_body(first);
    backend->destroy_body(second);
    for (const BodyHandle body : taken) {
        backend->destroy_body(body);
    }
}
