// Play camera authoring in the editor (0032:T001a, ADR-0029 section 1): the Inspector's clamp,
// Add/Remove Camera and its value interactions through the PhysicsEdit history entry, an entity
// delete and its undo, a save/load of the edited scene and the "why Play does not use it" message,
// all through the ImGui-free code the Inspector calls.

#include <aurore/scene_io/scene.hpp>
#include <aurore/world/camera_eligibility.hpp>
#include <aurore/world/components.hpp>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "../editor/camera_authoring.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/physics_authoring.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "fake_rhi.hpp"
#include "world_fields_support.hpp"

using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::editor::EditHistory;
using aurore::editor::PhysicsState;
using aurore::editor::SceneAssets;
using aurore::editor::SelectionState;
using aurore::scene_io::Scene;
using aurore::world::Camera;
using aurore::world::CharacterController;
using aurore::world::Transform;

namespace editor = aurore::editor;

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();

struct World {
    aurore::test::NullDevice device;
    aurore::assets::AssetDatabase assets_db;
    aurore::residency::ResidencyManager assets_gpu{device, assets_db,
                                                   aurore::core::jobs::engine_pool()};
    SceneAssets assets{assets_db, assets_gpu};
    Scene scene;
    SelectionState selection;
    EditHistory history;

    aurore::ecs::Registry& registry() {
        return scene.registry();
    }
    Entity make(Entity parent = kNullEntity) {
        return editor::create_entity(scene, parent);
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

} // namespace

TEST_CASE("an edit of a camera keeps every value valid for the scene loader", "[editor][camera]") {
    Camera camera{};
    aurore::test::settle_fields(camera);
    CHECK(camera == Camera{}); // the defaults are inside the limits

    // Out of range values land on the limits.
    camera = Camera{.fov_degrees = 500.0F,
                    .near_plane = -1.0F,
                    .far_plane = 1e9F,
                    .distance = 0.0F,
                    .pivot_height = 99.0F,
                    .min_pitch_degrees = -200.0F,
                    .max_pitch_degrees = 200.0F,
                    .sensitivity = 1.0F,
                    .follow_damping = -3.0F,
                    .collision_radius = 7.0F};
    aurore::test::settle_fields(camera);
    CHECK(camera.fov_degrees == aurore::world::kMaxCameraFovDegrees);
    CHECK(camera.near_plane == aurore::world::kMinCameraNearPlane);
    CHECK(camera.far_plane == aurore::world::kMaxCameraFarPlane);
    CHECK(camera.distance == aurore::world::kMinCameraDistance);
    CHECK(camera.pivot_height == aurore::world::kMaxCameraPivotHeight);
    CHECK(camera.min_pitch_degrees == -aurore::world::kMaxCameraPitchDegrees);
    CHECK(camera.max_pitch_degrees == aurore::world::kMaxCameraPitchDegrees);
    CHECK(camera.sensitivity == aurore::world::kMaxCameraSensitivity);
    CHECK(camera.follow_damping == 0.0F);
    CHECK(camera.collision_radius == aurore::world::kMaxCameraCollisionRadius);
    CHECK(aurore::world::valid_camera(camera));

    // A non-finite value takes the default.
    camera = Camera{.fov_degrees = kNaN,
                    .near_plane = kInf,
                    .far_plane = kNaN,
                    .distance = -kInf,
                    .pivot_height = kNaN,
                    .min_pitch_degrees = kNaN,
                    .max_pitch_degrees = kNaN,
                    .sensitivity = kNaN,
                    .follow_damping = kNaN,
                    .collision_radius = kNaN};
    aurore::test::settle_fields(camera);
    CHECK(camera.fov_degrees == Camera{}.fov_degrees);
    CHECK(camera.near_plane == Camera{}.near_plane);
    CHECK(camera.far_plane == Camera{}.far_plane);
    CHECK(camera.distance == Camera{}.distance);
    CHECK(camera.min_pitch_degrees == Camera{}.min_pitch_degrees);
    CHECK(camera.collision_radius == Camera{}.collision_radius);
    CHECK(aurore::world::valid_camera(camera));

    // The near plane wins over the far plane, the lower pitch limit over the upper one.
    camera = Camera{.near_plane = 5.0F, .far_plane = 1.0F};
    aurore::test::settle_fields(camera);
    CHECK(camera.near_plane == 5.0F);
    CHECK(camera.far_plane == 5.0F + aurore::world::kMinCameraPlaneGap);
    camera = Camera{.min_pitch_degrees = 89.0F, .max_pitch_degrees = -89.0F};
    aurore::test::settle_fields(camera);
    CHECK(camera.min_pitch_degrees ==
          aurore::world::kMaxCameraPitchDegrees - aurore::world::kMinCameraPitchGapDegrees);
    CHECK(camera.max_pitch_degrees == aurore::world::kMaxCameraPitchDegrees);
    CHECK(aurore::world::valid_camera(camera));

    // Every corner of the limits is valid.
    for (const float near_plane :
         {aurore::world::kMinCameraNearPlane, aurore::world::kMaxCameraNearPlane}) {
        for (const float pitch : {-89.0F, 0.0F, 89.0F}) {
            Camera corner{.near_plane = near_plane,
                          .far_plane = 0.0F,
                          .min_pitch_degrees = pitch,
                          .max_pitch_degrees = pitch,
                          .sensitivity = 0.0F,
                          .collision_radius = 0.0F};
            aurore::test::settle_fields(corner);
            INFO(near_plane << " " << pitch);
            CHECK(aurore::world::valid_camera(corner));
        }
    }
}

TEST_CASE("Add and Remove Camera are one undo step each with the exact state",
          "[editor][camera][history]") {
    World world;
    const Entity entity = world.make();
    const PhysicsState empty = world.state(entity);

    REQUIRE(editor::add_camera(world.registry(), world.history, entity));
    CHECK(world.registry().get<Camera>(entity) == Camera{});
    CHECK_FALSE(editor::add_camera(world.registry(), world.history, entity));
    CHECK(world.history.undo_count() == 1);
    const PhysicsState added = world.state(entity);
    CHECK(added.camera == Camera{});
    CHECK_FALSE(added.rigid_body.has_value());
    CHECK_FALSE(added.character_controller.has_value());

    REQUIRE(editor::remove_camera(world.registry(), world.history, entity));
    CHECK_FALSE(world.registry().has<Camera>(entity));
    CHECK_FALSE(editor::remove_camera(world.registry(), world.history, entity));
    CHECK(world.history.undo_count() == 2);

    world.selection.clear();
    REQUIRE(world.undo());
    CHECK(editor::same_physics(world.state(entity), added));
    CHECK(world.selection.selected(world.registry()) == entity);
    REQUIRE(world.undo());
    CHECK(editor::same_physics(world.state(entity), empty));
    CHECK_FALSE(world.undo());
    REQUIRE(world.redo());
    REQUIRE(world.redo());
    CHECK_FALSE(world.registry().has<Camera>(entity));

    CHECK_FALSE(editor::add_camera(world.registry(), world.history, kNullEntity));
    CHECK_FALSE(editor::remove_camera(world.registry(), world.history, kNullEntity));
}

TEST_CASE("One camera value interaction is one entry and keeps the character",
          "[editor][camera][history]") {
    World world;
    const Entity entity = world.make();
    REQUIRE(editor::add_character_controller(world.registry(), world.history, entity));
    REQUIRE(editor::add_camera(world.registry(), world.history, entity));
    const PhysicsState start = world.state(entity);
    REQUIRE(world.history.undo_count() == 2);

    // A drag of the distance over many frames, as the Inspector does it (clamped).
    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity, start);
    for (int frame = 1; frame <= 10; ++frame) {
        auto& camera = world.registry().get<Camera>(entity);
        camera.distance = 4.0F + (3.0F * static_cast<float>(frame));
        aurore::test::settle_fields(camera);
    }
    world.history.end_edit<aurore::editor::PhysicsState>(world.registry());
    CHECK(world.history.undo_count() == 3);
    CHECK(world.registry().get<Camera>(entity).distance == aurore::world::kMaxCameraDistance);

    // A drag that returns to where it started records nothing.
    const PhysicsState dragged = world.state(entity);
    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity);
    world.registry().get<Camera>(entity).fov_degrees = 90.0F;
    world.registry().get<Camera>(entity).fov_degrees = dragged.camera->fov_degrees;
    world.history.end_edit<aurore::editor::PhysicsState>(world.registry());
    CHECK(world.history.undo_count() == 3);

    // Undo restores the distance only; the character is untouched; redo reapplies.
    REQUIRE(world.undo());
    CHECK(editor::same_physics(world.state(entity), start));
    CHECK(world.state(entity).character_controller == CharacterController{});
    REQUIRE(world.redo());
    CHECK(editor::same_physics(world.state(entity), dragged));

    // A character operation keeps the camera, and the other way round.
    REQUIRE(editor::remove_character_controller(world.registry(), world.history, entity));
    CHECK(world.state(entity).camera == dragged.camera);
    REQUIRE(world.undo());
    REQUIRE(editor::remove_camera(world.registry(), world.history, entity));
    CHECK(world.state(entity).character_controller == CharacterController{});
    REQUIRE(world.undo());
    CHECK(editor::same_physics(world.state(entity), dragged));
}

TEST_CASE("A camera follows its entity through a delete, its undo and a save/load",
          "[editor][camera][history]") {
    World world;
    const Entity entity = world.make();
    REQUIRE(editor::add_camera(world.registry(), world.history, entity));
    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity);
    world.registry().get<Camera>(entity).pivot_height = 2.25F;
    world.history.end_edit<aurore::editor::PhysicsState>(world.registry());

    REQUIRE(world.history.erase(world.scene, world.selection, entity));
    REQUIRE(world.undo()); // restored under a new handle, with its component
    const Entity restored = world.selection.selected(world.registry());
    REQUIRE(world.registry().valid(restored));
    REQUIRE(world.registry().has<Camera>(restored));
    CHECK(world.registry().get<Camera>(restored).pivot_height == 2.25F);

    // The edited scene saves and loads the camera exactly.
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "aurore_editor_camera_authoring.json";
    REQUIRE(world.scene.save(path));
    Scene loaded;
    REQUIRE(loaded.load(path));
    std::filesystem::remove(path);
    const auto loaded_cameras = loaded.registry().pool_for<Camera>().entities();
    REQUIRE(loaded_cameras.size() == 1);
    const Entity loaded_entity{.index = loaded_cameras[0],
                               .generation = loaded.registry().generation_of(loaded_cameras[0])};
    CHECK(loaded.registry().get<Camera>(loaded_entity) == world.registry().get<Camera>(restored));

    // The value entry and the add entry now refer to the restored entity.
    REQUIRE(world.undo());
    CHECK(world.registry().get<Camera>(restored).pivot_height == Camera{}.pivot_height);
    REQUIRE(world.undo());
    CHECK_FALSE(world.registry().has<Camera>(restored));
    REQUIRE(world.redo());
    CHECK(world.registry().get<Camera>(restored) == Camera{});
}

TEST_CASE("camera_status_message says why Play does not use a camera",
          "[editor][camera][eligibility]") {
    using aurore::world::camera_ineligibility_message;
    using aurore::world::CameraIneligibility;
    World world;
    const Entity plain = world.make();
    CHECK_FALSE(editor::camera_status_message(world.registry(), plain).has_value());
    CHECK_FALSE(editor::camera_status_message(world.registry(), kNullEntity).has_value());

    const Entity first = world.make();
    REQUIRE(editor::add_camera(world.registry(), world.history, first));
    CHECK_FALSE(editor::camera_status_message(world.registry(), first).has_value());

    const Entity second = world.make();
    REQUIRE(editor::add_camera(world.registry(), world.history, second));
    const std::optional<std::string> ignored =
        editor::camera_status_message(world.registry(), second);
    REQUIRE(ignored.has_value());
    CHECK(*ignored ==
          "Play uses one camera, entity " + std::to_string(first.index) + "; this one is ignored.");

    const Entity child = world.make(plain);
    REQUIRE(editor::add_camera(world.registry(), world.history, child));
    CHECK(editor::camera_status_message(world.registry(), child) ==
          std::string(camera_ineligibility_message(CameraIneligibility::HasParent)));

    // An invalid first camera hands Play to the second one.
    world.registry().get<Camera>(first).distance = 100.0F;
    CHECK(editor::camera_status_message(world.registry(), first) ==
          std::string(camera_ineligibility_message(CameraIneligibility::InvalidCamera)));
    CHECK_FALSE(editor::camera_status_message(world.registry(), second).has_value());
    CHECK(aurore::world::choose_play_camera(world.registry()).chosen == second);
}
