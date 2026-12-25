// Collision authoring in the editor (0026:T003, ADR-0025 sections 5 and 7): the Inspector's
// limits, the mesh-bounds fit, the add/remove/shape/fit/motion operations and the PhysicsEdit
// history entry, all through the ImGui-free code the Inspector calls.

#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/physics_eligibility.hpp>

#include <catch2/catch_test_macros.hpp>
#include <limits>
#include <optional>
#include <string_view>
#include <variant>

#include "../editor/edit_history.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/physics_authoring.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "fake_rhi.hpp"
#include "world_fields_support.hpp"

using aurore::assets::MeshAsset;
using aurore::assets::MeshBounds;
using aurore::assets::SubMesh;
using aurore::core::AssetId;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::editor::ColliderShapeKind;
using aurore::editor::EditHistory;
using aurore::editor::PhysicsState;
using aurore::editor::SceneAssets;
using aurore::editor::SelectionState;
using aurore::physics::BoxShape;
using aurore::physics::MotionType;
using aurore::physics::SphereShape;
using aurore::scene_io::Scene;
using aurore::world::Collider;
using aurore::world::MeshRenderer;
using aurore::world::RigidBody;
using aurore::world::Transform;

namespace editor = aurore::editor;

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr float kThird = 1.0F / 3.0F;

// A real SceneAssets over a no-op device, a Scene, the shared selection and a history.
struct World {
    aurore::test::NullDevice device;
    aurore::assets::AssetDatabase assets_db;
    aurore::residency::ResidencyManager assets_gpu{device, assets_db,
                                                   aurore::core::jobs::engine_pool()};
    SceneAssets assets{assets_db, assets_gpu};
    Scene scene;
    SelectionState selection;
    EditHistory history;
    // A mesh whose bounds are off-centre: min (-1, 0, -0.5), max (1, 2, 0.5).
    AssetId mesh = assets.register_procedural_mesh(MeshAsset{
        .vertex_buffer = {},
        .index_buffer = {},
        .index_count = 0,
        .bounds = {.min = {-1.0F, 0.0F, -0.5F}, .max = {1.0F, 2.0F, 0.5F}, .valid = true},
    });

    aurore::ecs::Registry& registry() {
        return scene.registry();
    }
    Entity make(const Transform& transform = {}, Entity parent = kNullEntity) {
        const Entity entity = editor::create_entity(scene, parent);
        registry().get<Transform>(entity) = transform;
        return entity;
    }
    Entity make_mesh(const Transform& transform, const AssetId& id, std::uint32_t first_index = 0) {
        const Entity entity = make(transform);
        registry().emplace<MeshRenderer>(entity,
                                         MeshRenderer{.mesh = id, .first_index = first_index});
        return entity;
    }
    PhysicsState state(Entity entity) {
        return editor::capture_physics(registry(), entity);
    }
    bool undo() {
        return history.undo(scene, selection);
    }
    bool redo() {
        return history.redo(scene, selection);
    }
};

const BoxShape& box_of(const Collider& collider) {
    REQUIRE(std::holds_alternative<BoxShape>(collider.shape));
    return std::get<BoxShape>(collider.shape);
}

float radius_of(const Collider& collider) {
    REQUIRE(std::holds_alternative<SphereShape>(collider.shape));
    return std::get<SphereShape>(collider.shape).radius;
}

} // namespace

TEST_CASE("an edit of a rigid body keeps values inside the Inspector limits", "[editor][physics]") {
    RigidBody body{
        .motion_type = MotionType::Dynamic, .mass = 0.0F, .friction = -1.0F, .restitution = 2.0F};
    aurore::test::settle_fields(body);
    CHECK(body.mass == aurore::world::kMinMass);
    CHECK(body.friction == 0.0F);
    CHECK(body.restitution == 1.0F);
    CHECK(body.motion_type == MotionType::Dynamic);

    body = RigidBody{
        .motion_type = MotionType::Static, .mass = 1.0e9F, .friction = 50.0F, .restitution = -0.5F};
    aurore::test::settle_fields(body);
    CHECK(body.mass == aurore::world::kMaxMass);
    CHECK(body.friction == aurore::world::kMaxFriction);
    CHECK(body.restitution == 0.0F);

    // Non-finite values take the component defaults.
    body = RigidBody{
        .motion_type = MotionType::Dynamic, .mass = kNaN, .friction = kInf, .restitution = -kInf};
    aurore::test::settle_fields(body);
    CHECK(body.mass == 1.0F);
    CHECK(body.friction == 0.5F);
    CHECK(body.restitution == 0.0F);

    // Values inside the limits are kept exactly.
    body = RigidBody{.motion_type = MotionType::Kinematic,
                     .mass = kThird,
                     .friction = kThird,
                     .restitution = kThird};
    aurore::test::settle_fields(body);
    CHECK(body.mass == kThird);
    CHECK(body.friction == kThird);
    CHECK(body.restitution == kThird);
    CHECK(aurore::world::valid_rigid_body(body));
}

TEST_CASE("clamp_collider keeps the centre and dimensions inside the limits", "[editor][physics]") {
    Collider box{.center = {kNaN, 2.0e5F, -2.0e5F},
                 .shape = BoxShape{.half_extents = {0.0F, kInf, 5000.0F}}};
    editor::clamp_collider(box);
    CHECK(box.center == Vec3{0.0F, editor::kMaxColliderCenter, -editor::kMaxColliderCenter});
    CHECK(box_of(box).half_extents ==
          Vec3{editor::kMinColliderSize, editor::kDefaultColliderSize, editor::kMaxColliderSize});
    CHECK(aurore::world::valid_collider(box));

    Collider sphere{.center = {kThird, -kThird, 1.0F}, .shape = SphereShape{.radius = -3.0F}};
    editor::clamp_collider(sphere);
    CHECK(sphere.center == Vec3{kThird, -kThird, 1.0F});
    CHECK(radius_of(sphere) == editor::kMinColliderSize);

    sphere.shape = SphereShape{.radius = kNaN};
    editor::clamp_collider(sphere);
    CHECK(radius_of(sphere) == editor::kDefaultColliderSize);
}

TEST_CASE("fit_collider takes the centre and half extents of the scaled bounds",
          "[editor][physics][fit]") {
    const MeshBounds bounds{.min = {-1.0F, 0.0F, -0.5F}, .max = {1.0F, 2.0F, 0.5F}, .valid = true};

    const Collider box = editor::fit_collider(bounds, {2.0F, 3.0F, 1.0F}, ColliderShapeKind::Box);
    CHECK(box.center == Vec3{0.0F, 3.0F, 0.0F});
    CHECK(box_of(box).half_extents == Vec3{2.0F, 3.0F, 0.5F});

    // The sphere has the same centre and the largest half extent.
    const Collider sphere =
        editor::fit_collider(bounds, {2.0F, 3.0F, 1.0F}, ColliderShapeKind::Sphere);
    CHECK(sphere.center == Vec3{0.0F, 3.0F, 0.0F});
    CHECK(radius_of(sphere) == 3.0F);

    // A mirrored axis: the extents use the absolute scale, the centre follows the mirror.
    const Collider mirrored =
        editor::fit_collider(bounds, {1.0F, -2.0F, 1.0F}, ColliderShapeKind::Box);
    CHECK(mirrored.center == Vec3{0.0F, -2.0F, 0.0F});
    CHECK(box_of(mirrored).half_extents == Vec3{1.0F, 2.0F, 0.5F});

    // A flat mesh (zero thickness) and a huge one stay inside the limits.
    const MeshBounds flat{.min = {-5.0F, 0.0F, -5.0F}, .max = {5.0F, 0.0F, 5.0F}, .valid = true};
    CHECK(box_of(editor::fit_collider(flat, {1.0F, 1.0F, 1.0F}, ColliderShapeKind::Box))
              .half_extents == Vec3{5.0F, editor::kMinColliderSize, 5.0F});
    CHECK(box_of(editor::fit_collider(flat, {1000.0F, 1.0F, 1.0F}, ColliderShapeKind::Box))
              .half_extents.x == editor::kMaxColliderSize);
}

TEST_CASE("fit_collider falls back to the default collider without usable bounds",
          "[editor][physics][fit]") {
    const Vec3 one{1.0F, 1.0F, 1.0F};
    const auto check_default = [](const Collider& collider) {
        CHECK(collider.center == Vec3{0.0F, 0.0F, 0.0F});
        CHECK(box_of(collider).half_extents == Vec3{editor::kDefaultColliderSize});
    };
    check_default(editor::fit_collider(std::nullopt, one, ColliderShapeKind::Box));
    check_default(editor::fit_collider(MeshBounds{}, one, ColliderShapeKind::Box)); // unmeasured
    const MeshBounds bounds{.min = {-1.0F, -1.0F, -1.0F}, .max = {1.0F, 1.0F, 1.0F}, .valid = true};
    check_default(editor::fit_collider(bounds, {kNaN, 1.0F, 1.0F}, ColliderShapeKind::Box));
    CHECK(radius_of(editor::fit_collider(std::nullopt, one, ColliderShapeKind::Sphere)) ==
          editor::kDefaultColliderSize);
}

TEST_CASE("entity_mesh_bounds reads the drawn sub-mesh and rejects unusable bounds",
          "[editor][physics][fit]") {
    World world;
    const AssetId model = world.assets.register_procedural_mesh(MeshAsset{
        .vertex_buffer = {},
        .index_buffer = {},
        .index_count = 9,
        .bounds = {.min = {0.0F, 0.0F, 0.0F}, .max = {12.0F, 2.0F, 2.0F}, .valid = true},
        .sub_meshes = {
            SubMesh{
                .first_index = 0,
                .index_count = 3,
                .bounds = {.min = {0.0F, 0.0F, 0.0F}, .max = {2.0F, 2.0F, 2.0F}, .valid = true}},
            SubMesh{
                .first_index = 3,
                .index_count = 6,
                .bounds = {.min = {10.0F, 0.0F, 0.0F}, .max = {12.0F, 2.0F, 2.0F}, .valid = true}},
        }});
    const Entity second = world.make_mesh(Transform{}, model, 3);
    const auto bounds = editor::entity_mesh_bounds(world.registry(), world.assets, second);
    REQUIRE(bounds.has_value());
    CHECK(bounds->min == Vec3{10.0F, 0.0F, 0.0F});
    CHECK(bounds->max == Vec3{12.0F, 2.0F, 2.0F});

    // No sub-mesh at that index, an unloaded asset, unmeasured or inverted bounds, no mesh.
    CHECK_FALSE(editor::entity_mesh_bounds(world.registry(), world.assets,
                                           world.make_mesh(Transform{}, model, 1)));
    CHECK_FALSE(editor::entity_mesh_bounds(world.registry(), world.assets,
                                           world.make_mesh(Transform{}, AssetId::generate())));
    const AssetId unmeasured = world.assets.register_procedural_mesh(MeshAsset{});
    CHECK_FALSE(editor::entity_mesh_bounds(world.registry(), world.assets,
                                           world.make_mesh(Transform{}, unmeasured)));
    const AssetId inverted = world.assets.register_procedural_mesh(MeshAsset{
        .vertex_buffer = {},
        .index_buffer = {},
        .index_count = 0,
        .bounds = {.min = {1.0F, 0.0F, 0.0F}, .max = {-1.0F, 1.0F, 1.0F}, .valid = true}});
    CHECK_FALSE(editor::entity_mesh_bounds(world.registry(), world.assets,
                                           world.make_mesh(Transform{}, inverted)));
    CHECK_FALSE(editor::entity_mesh_bounds(world.registry(), world.assets, world.make()));
}

TEST_CASE("Add Collider fits a mesh entity once and starts a mesh-less entity at the default",
          "[editor][physics][fit]") {
    World world;
    const Entity mesh_entity = world.make_mesh(Transform{.scale = {2.0F, 0.5F, 1.0F}}, world.mesh);
    // A mesh never has a collider until the user adds one.
    CHECK_FALSE(world.registry().has<Collider>(mesh_entity));

    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, mesh_entity,
                                 ColliderShapeKind::Box));
    const Collider fitted = world.registry().get<Collider>(mesh_entity);
    CHECK(fitted.center == Vec3{0.0F, 0.5F, 0.0F});
    CHECK(box_of(fitted).half_extents == Vec3{2.0F, 0.5F, 0.5F});
    CHECK(world.history.undo_count() == 1);

    // The copy is not linked to the scale afterwards.
    world.registry().get<Transform>(mesh_entity).scale = {10.0F, 10.0F, 10.0F};
    CHECK(world.registry().get<Collider>(mesh_entity) == fitted);

    // An entity that already has one is refused and nothing is recorded.
    CHECK_FALSE(editor::add_collider(world.registry(), world.assets, world.history, mesh_entity,
                                     ColliderShapeKind::Sphere));
    CHECK(world.history.undo_count() == 1);

    const Entity plain = world.make();
    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, plain,
                                 ColliderShapeKind::Sphere));
    CHECK(world.registry().get<Collider>(plain).center == Vec3{0.0F, 0.0F, 0.0F});
    CHECK(radius_of(world.registry().get<Collider>(plain)) == editor::kDefaultColliderSize);
}

TEST_CASE("Fit to Mesh refits the existing shape to the current scale as one undo step",
          "[editor][physics][fit]") {
    World world;
    const Entity entity = world.make_mesh(Transform{}, world.mesh);
    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, entity,
                                 ColliderShapeKind::Sphere));
    const Collider before = world.registry().get<Collider>(entity);
    CHECK(radius_of(before) == 1.0F);

    // Unchanged scale: nothing to refit, nothing recorded.
    CHECK_FALSE(
        editor::fit_collider_to_mesh(world.registry(), world.assets, world.history, entity));
    CHECK(world.history.undo_count() == 1);

    world.registry().get<Transform>(entity).scale = {3.0F, 1.0F, 1.0F};
    REQUIRE(editor::fit_collider_to_mesh(world.registry(), world.assets, world.history, entity));
    CHECK(radius_of(world.registry().get<Collider>(entity)) == 3.0F);
    CHECK(world.history.undo_count() == 2);
    REQUIRE(world.undo());
    CHECK(world.registry().get<Collider>(entity) == before);

    // Fit needs both a Collider and a MeshRenderer.
    const Entity plain = world.make();
    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, plain,
                                 ColliderShapeKind::Box));
    CHECK_FALSE(editor::fit_collider_to_mesh(world.registry(), world.assets, world.history, plain));
    CHECK_FALSE(editor::fit_collider_to_mesh(world.registry(), world.assets, world.history,
                                             world.make_mesh(Transform{}, world.mesh)));
}

TEST_CASE("with_shape_kind keeps the centre and converts the size", "[editor][physics]") {
    const Collider box{.center = {kThird, 1.0F, -2.0F},
                       .shape = BoxShape{.half_extents = {0.25F, 2.0F, 0.5F}}};
    const Collider sphere = editor::with_shape_kind(box, ColliderShapeKind::Sphere);
    CHECK(sphere.center == box.center);
    CHECK(radius_of(sphere) == 2.0F);
    const Collider back = editor::with_shape_kind(sphere, ColliderShapeKind::Box);
    CHECK(back.center == box.center);
    CHECK(box_of(back).half_extents == Vec3{2.0F, 2.0F, 2.0F});
    CHECK(editor::with_shape_kind(box, ColliderShapeKind::Box) == box);
}

TEST_CASE("Each physics operation is one undo step that restores the exact state",
          "[editor][physics][history]") {
    World world;
    const Entity entity = world.make();

    REQUIRE(editor::add_rigid_body(world.registry(), world.history, entity));
    CHECK(world.registry().get<RigidBody>(entity).motion_type == MotionType::Static); // default
    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, entity,
                                 ColliderShapeKind::Box));
    for (int i = 0; i < 2; ++i) { // choosing the present motion records nothing
        world.history.begin_edit<PhysicsState>(world.registry(), entity);
        world.registry().get<RigidBody>(entity).motion_type = MotionType::Dynamic;
        world.history.end_edit<PhysicsState>(world.registry());
        CHECK(world.history.undo_count() == 3);
    }
    REQUIRE(editor::set_collider_shape(world.registry(), world.history, entity,
                                       ColliderShapeKind::Sphere));
    CHECK_FALSE(editor::set_collider_shape(world.registry(), world.history, entity,
                                           ColliderShapeKind::Sphere));
    const PhysicsState full = world.state(entity);
    REQUIRE(editor::remove_rigid_body(world.registry(), world.history, entity));
    REQUIRE(editor::remove_collider(world.registry(), world.history, entity));
    CHECK_FALSE(editor::remove_collider(world.registry(), world.history, entity));
    CHECK(world.history.undo_count() == 6);
    CHECK_FALSE(world.registry().has<RigidBody>(entity));
    CHECK_FALSE(world.registry().has<Collider>(entity));

    // Undo the two removals: the exact state comes back and the entity is selected.
    world.selection.clear();
    REQUIRE(world.undo());
    REQUIRE(world.undo());
    CHECK(editor::same_physics(world.state(entity), full));
    CHECK(world.selection.selected(world.registry()) == entity);

    // Undo the shape change: a box again with its earlier size.
    REQUIRE(world.undo());
    CHECK(box_of(world.registry().get<Collider>(entity)).half_extents ==
          Vec3{editor::kDefaultColliderSize});
    // Undo the motion type, the collider and the body: nothing left.
    REQUIRE(world.undo());
    CHECK(world.registry().get<RigidBody>(entity).motion_type == MotionType::Static);
    REQUIRE(world.undo());
    CHECK_FALSE(world.registry().has<Collider>(entity));
    REQUIRE(world.undo());
    CHECK_FALSE(world.registry().has<RigidBody>(entity));
    CHECK_FALSE(world.undo());

    // Redo everything back to the empty end state, then one undo brings the full state.
    for (int i = 0; i < 6; ++i) {
        REQUIRE(world.redo());
    }
    CHECK(world.state(entity).rigid_body == std::nullopt);
    CHECK(world.state(entity).collider == std::nullopt);
    REQUIRE(world.undo());
    REQUIRE(world.undo());
    CHECK(editor::same_physics(world.state(entity), full));
}

TEST_CASE("One physics interaction is one entry and an unchanged one is none",
          "[editor][physics][history]") {
    World world;
    const Entity entity = world.make();
    REQUIRE(editor::add_rigid_body(world.registry(), world.history, entity));
    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, entity,
                                 ColliderShapeKind::Box));
    const PhysicsState start = world.state(entity);

    // A drag: many frames of changes between begin and end.
    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity);
    CHECK(world.history.edit_open<aurore::editor::PhysicsState>());
    for (int frame = 1; frame <= 10; ++frame) {
        world.registry().get<RigidBody>(entity).mass = 1.0F + static_cast<float>(frame) * kThird;
    }
    world.history.end_edit<aurore::editor::PhysicsState>(world.registry());
    CHECK_FALSE(world.history.edit_open<aurore::editor::PhysicsState>());
    CHECK(world.history.undo_count() == 3);
    const PhysicsState dragged = world.state(entity);

    // A drag that returns to where it started records nothing.
    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity);
    world.registry().get<RigidBody>(entity).mass = 99.0F;
    world.registry().get<RigidBody>(entity).mass = dragged.rigid_body->mass;
    world.history.end_edit<aurore::editor::PhysicsState>(world.registry());
    CHECK(world.history.undo_count() == 3);

    // An interaction opened with a given before-value records from it (the widget changed the
    // value in the frame that activated it).
    world.registry().get<Collider>(entity).center.y = 0.75F;
    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity, dragged);
    world.history.end_edit<aurore::editor::PhysicsState>(world.registry());
    CHECK(world.history.undo_count() == 4);

    REQUIRE(world.undo());
    CHECK(editor::same_physics(world.state(entity), dragged));
    REQUIRE(world.undo());
    CHECK(editor::same_physics(world.state(entity), start));
}

TEST_CASE("A physics interaction and the other kinds end each other, and undo ends it first",
          "[editor][physics][history]") {
    World world;
    const Entity entity = world.make();
    REQUIRE(editor::add_rigid_body(world.registry(), world.history, entity));

    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity);
    world.registry().get<RigidBody>(entity).friction = 2.0F;
    world.history.begin_edit<aurore::world::Transform>(world.registry(), entity);
    CHECK_FALSE(world.history.edit_open<aurore::editor::PhysicsState>());
    CHECK(world.history.undo_count() == 2);

    world.registry().get<Transform>(entity).position.x = 4.0F;
    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity);
    CHECK_FALSE(world.history.edit_open<aurore::world::Transform>());
    CHECK(world.history.undo_count() == 3);

    // The open physics interaction is ended by the undo and becomes the entry it undoes.
    world.registry().get<RigidBody>(entity).restitution = 0.5F;
    REQUIRE(world.undo());
    CHECK_FALSE(world.history.edit_open<aurore::editor::PhysicsState>());
    CHECK(world.registry().get<RigidBody>(entity).restitution == 0.0F);
    CHECK(world.history.undo_count() == 3);

    // A deleted target records nothing.
    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity);
    world.registry().destroy(entity);
    world.history.end_edit<aurore::editor::PhysicsState>(world.registry());
    CHECK(world.history.undo_count() == 3);
}

TEST_CASE("A physics entry follows its entity through a delete and its undo",
          "[editor][physics][history]") {
    World world;
    const Entity entity = world.make();
    REQUIRE(editor::add_rigid_body(world.registry(), world.history, entity));
    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, entity,
                                 ColliderShapeKind::Sphere));
    REQUIRE(world.history.erase(world.scene, world.selection, entity));
    REQUIRE(world.undo()); // restored under a new handle
    const Entity restored = world.selection.selected(world.registry());
    REQUIRE(world.registry().valid(restored));
    CHECK(world.registry().has<Collider>(restored));

    // The collider entry now refers to the restored entity.
    REQUIRE(world.undo());
    CHECK_FALSE(world.registry().has<Collider>(restored));
    CHECK(world.registry().has<RigidBody>(restored));
    REQUIRE(world.redo());
    CHECK(radius_of(world.registry().get<Collider>(restored)) == editor::kDefaultColliderSize);
}

TEST_CASE("A physics entry whose entity is gone clears the history and changes nothing",
          "[editor][physics][history]") {
    World world;
    const Entity entity = world.make();
    const Entity other = world.make();
    REQUIRE(editor::add_rigid_body(world.registry(), world.history, entity));
    world.registry().destroy(entity);
    CHECK_FALSE(world.undo());
    CHECK_FALSE(world.history.can_undo());
    CHECK_FALSE(world.history.can_redo());
    CHECK_FALSE(world.registry().has<RigidBody>(other));
}

TEST_CASE("physics_status_message explains why an entity is not a physics body",
          "[editor][physics][eligibility]") {
    using aurore::world::physics_ineligibility_message;
    using aurore::world::PhysicsIneligibility;
    World world;
    const auto status = [&](Entity entity) {
        return editor::physics_status_message(world.registry(), entity);
    };

    // No physics component: nothing to explain.
    const Entity plain = world.make();
    CHECK_FALSE(status(plain).has_value());

    const Entity collider_only = world.make();
    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, collider_only,
                                 ColliderShapeKind::Box));
    CHECK(status(collider_only) ==
          physics_ineligibility_message(PhysicsIneligibility::MissingRigidBody));

    const Entity body_only = world.make();
    REQUIRE(editor::add_rigid_body(world.registry(), world.history, body_only));
    CHECK(status(body_only) ==
          physics_ineligibility_message(PhysicsIneligibility::MissingCollider));

    // Completing it makes it eligible: no message.
    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, body_only,
                                 ColliderShapeKind::Sphere));
    CHECK_FALSE(status(body_only).has_value());

    const Entity child = world.make(Transform{}, body_only);
    REQUIRE(editor::add_rigid_body(world.registry(), world.history, child));
    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, child,
                                 ColliderShapeKind::Box));
    CHECK(status(child) == physics_ineligibility_message(PhysicsIneligibility::HasParent));

    // An invalid value written by something other than the Inspector (a corrupt state).
    world.registry().get<Collider>(body_only).center.x = kNaN;
    CHECK(status(body_only) ==
          physics_ineligibility_message(PhysicsIneligibility::InvalidCollider));
}
