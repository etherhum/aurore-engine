// Character authoring in the editor (0031:T002a, ADR-0028 section 4): the Inspector's limits,
// Add/Remove Character Controller and its value interactions through the PhysicsEdit history
// entry, the "why Play does not use it" message and the capsule outline, all through the
// ImGui-free code the Inspector and the viewport call.

#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/physics_eligibility.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <glm/geometric.hpp>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "../editor/collider_outline.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/physics_authoring.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "fake_rhi.hpp"
#include "world_fields_support.hpp"

using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::editor::ColliderShapeKind;
using aurore::editor::EditHistory;
using aurore::editor::PhysicsState;
using aurore::editor::SceneAssets;
using aurore::editor::SelectionState;
using aurore::editor::WorldSegment;
using aurore::scene_io::Scene;
using aurore::world::CharacterController;
using aurore::world::Collider;
using aurore::world::RigidBody;
using aurore::world::Transform;
using Catch::Approx;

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
    Entity make(const Transform& transform = {}, Entity parent = kNullEntity) {
        const Entity entity = editor::create_entity(scene, parent);
        registry().get<Transform>(entity) = transform;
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

// The distance from `point` to the capsule's axis segment, from the feet's bottom sphere centre
// to its top sphere centre.
float distance_to_axis(const Vec3& point, const Vec3& feet, const CharacterController& controller) {
    const float low = feet.y + controller.radius;
    const float high = feet.y + controller.height - controller.radius;
    const float y = std::clamp(point.y, low, high);
    const Vec3 nearest{feet.x, y, feet.z};
    const Vec3 d = point - nearest;
    return glm::length(d);
}

} // namespace

TEST_CASE("an edit of a character keeps every value valid for the scene loader",
          "[editor][character]") {
    CharacterController controller{.radius = -1.0F,
                                   .height = 100.0F,
                                   .walk_speed = 50.0F,
                                   .jump_height = -2.0F,
                                   .max_slope_degrees = 95.0F,
                                   .step_height = 9.0F};
    aurore::test::settle_fields(controller);
    CHECK(controller.radius == aurore::world::kMinCharacterRadius);
    CHECK(controller.height == aurore::world::kMaxCharacterHeight);
    CHECK(controller.walk_speed == aurore::world::kMaxCharacterWalkSpeed);
    CHECK(controller.jump_height == 0.0F);
    CHECK(controller.max_slope_degrees == aurore::world::kMaxCharacterSlopeDegrees);
    CHECK(controller.step_height == aurore::world::kMaxCharacterStepHeight);
    CHECK(aurore::world::valid_character_controller(controller));

    // A non-finite value takes the default; a slope of 0 is raised to the minimum.
    CharacterController broken{.radius = kNaN,
                               .height = kInf,
                               .walk_speed = kNaN,
                               .jump_height = kInf,
                               .max_slope_degrees = 0.0F,
                               .step_height = kNaN};
    aurore::test::settle_fields(broken);
    const CharacterController defaults{};
    CHECK(broken.radius == defaults.radius);
    CHECK(broken.height == defaults.height);
    CHECK(broken.walk_speed == defaults.walk_speed);
    CHECK(broken.jump_height == defaults.jump_height);
    CHECK(broken.max_slope_degrees == aurore::world::kMinCharacterSlopeDegrees);
    CHECK(broken.step_height == defaults.step_height);
    CHECK(aurore::world::valid_character_controller(broken));

    // The height follows a radius dragged past half of it; the defaults are unchanged.
    CharacterController wide{};
    wide.radius = 1.5F;
    aurore::test::settle_fields(wide);
    CHECK(wide.radius == 1.5F);
    CHECK(wide.height == 3.0F);
    CHECK(aurore::world::valid_character_controller(wide));
    CharacterController unchanged{};
    aurore::test::settle_fields(unchanged);
    CHECK(unchanged == CharacterController{});
}

TEST_CASE("Add and Remove Character Controller are one undo step each with the exact state",
          "[editor][character][history]") {
    World world;
    const Entity entity = world.make();
    const PhysicsState empty = world.state(entity);

    REQUIRE(editor::add_character_controller(world.registry(), world.history, entity));
    CHECK(world.registry().get<CharacterController>(entity) == CharacterController{});
    CHECK_FALSE(editor::add_character_controller(world.registry(), world.history, entity));
    CHECK(world.history.undo_count() == 1);
    const PhysicsState added = world.state(entity);
    CHECK(added.character_controller == CharacterController{});
    CHECK_FALSE(added.rigid_body.has_value());
    CHECK_FALSE(added.collider.has_value());

    REQUIRE(editor::remove_character_controller(world.registry(), world.history, entity));
    CHECK_FALSE(world.registry().has<CharacterController>(entity));
    CHECK_FALSE(editor::remove_character_controller(world.registry(), world.history, entity));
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
    CHECK_FALSE(world.registry().has<CharacterController>(entity));

    // An invalid entity has nothing to add or remove.
    CHECK_FALSE(editor::add_character_controller(world.registry(), world.history, kNullEntity));
    CHECK_FALSE(editor::remove_character_controller(world.registry(), world.history, kNullEntity));
}

TEST_CASE("One character value interaction is one entry and keeps the other components",
          "[editor][character][history]") {
    World world;
    const Entity entity = world.make();
    REQUIRE(editor::add_rigid_body(world.registry(), world.history, entity));
    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, entity,
                                 ColliderShapeKind::Box));
    REQUIRE(editor::add_character_controller(world.registry(), world.history, entity));
    const PhysicsState start = world.state(entity);
    REQUIRE(world.history.undo_count() == 3);

    // A drag of the walking speed over many frames, as the Inspector does it (clamped).
    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity, start);
    for (int frame = 1; frame <= 10; ++frame) {
        auto& controller = world.registry().get<CharacterController>(entity);
        controller.walk_speed = 5.0F + (3.0F * static_cast<float>(frame));
        aurore::test::settle_fields(controller);
    }
    world.history.end_edit<aurore::editor::PhysicsState>(world.registry());
    CHECK(world.history.undo_count() == 4);
    CHECK(world.registry().get<CharacterController>(entity).walk_speed ==
          aurore::world::kMaxCharacterWalkSpeed);

    // A drag that returns to where it started records nothing.
    const PhysicsState dragged = world.state(entity);
    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity);
    world.registry().get<CharacterController>(entity).step_height = 1.0F;
    world.registry().get<CharacterController>(entity).step_height =
        dragged.character_controller->step_height;
    world.history.end_edit<aurore::editor::PhysicsState>(world.registry());
    CHECK(world.history.undo_count() == 4);

    // Undo restores the walking speed only; the body and collider are untouched; redo reapplies.
    REQUIRE(world.undo());
    CHECK(editor::same_physics(world.state(entity), start));
    REQUIRE(world.redo());
    CHECK(editor::same_physics(world.state(entity), dragged));

    // A collider operation on a character entity keeps its character.
    REQUIRE(editor::set_collider_shape(world.registry(), world.history, entity,
                                       ColliderShapeKind::Sphere));
    CHECK(world.state(entity).character_controller == dragged.character_controller);
    REQUIRE(world.undo());
    CHECK(editor::same_physics(world.state(entity), dragged));
}

TEST_CASE("A character entry follows its entity through a delete and its undo",
          "[editor][character][history]") {
    World world;
    const Entity entity = world.make(Transform{.position = {1.0F, 2.0F, 3.0F}});
    REQUIRE(editor::add_character_controller(world.registry(), world.history, entity));
    world.history.begin_edit<aurore::editor::PhysicsState>(world.registry(), entity);
    world.registry().get<CharacterController>(entity).jump_height = 2.5F;
    world.history.end_edit<aurore::editor::PhysicsState>(world.registry());

    REQUIRE(world.history.erase(world.scene, world.selection, entity));
    REQUIRE(world.undo()); // restored under a new handle, with its component
    const Entity restored = world.selection.selected(world.registry());
    REQUIRE(world.registry().valid(restored));
    REQUIRE(world.registry().has<CharacterController>(restored));
    CHECK(world.registry().get<CharacterController>(restored).jump_height == 2.5F);

    // The value entry and the add entry now refer to the restored entity.
    REQUIRE(world.undo());
    CHECK(world.registry().get<CharacterController>(restored).jump_height == 1.0F);
    REQUIRE(world.undo());
    CHECK_FALSE(world.registry().has<CharacterController>(restored));
    REQUIRE(world.redo());
    CHECK(world.registry().get<CharacterController>(restored) == CharacterController{});
}

TEST_CASE("character_status_message says why Play does not use a character",
          "[editor][character][eligibility]") {
    using aurore::world::character_ineligibility_message;
    using aurore::world::CharacterIneligibility;
    World world;
    const auto status = [&](Entity entity) {
        return editor::character_status_message(world.registry(), entity);
    };

    const Entity plain = world.make();
    CHECK_FALSE(status(plain).has_value());

    // An invalid first character is ignored; the next eligible one is the one Play uses.
    const Entity broken = world.make();
    REQUIRE(editor::add_character_controller(world.registry(), world.history, broken));
    const Entity player = world.make();
    REQUIRE(editor::add_character_controller(world.registry(), world.history, player));
    const Entity second = world.make();
    REQUIRE(editor::add_character_controller(world.registry(), world.history, second));
    world.registry().get<CharacterController>(broken).radius = kNaN; // not by the Inspector
    CHECK(status(broken) == std::string(character_ineligibility_message(
                                CharacterIneligibility::InvalidCharacterController)));
    CHECK_FALSE(status(player).has_value());
    CHECK(status(second) == "Play uses one character, entity " + std::to_string(player.index) +
                                "; this one is ignored.");

    // A child is never the character, and it does not hide a later root one.
    const Entity child = world.make(Transform{}, plain);
    REQUIRE(editor::add_character_controller(world.registry(), world.history, child));
    CHECK(status(child) ==
          std::string(character_ineligibility_message(CharacterIneligibility::HasParent)));

    // Removing the chosen one makes the next eligible one the character.
    REQUIRE(editor::remove_character_controller(world.registry(), world.history, player));
    CHECK_FALSE(status(second).has_value());

    // A character with a body is still the character; the body status explains it is not a body.
    REQUIRE(editor::add_rigid_body(world.registry(), world.history, second));
    REQUIRE(editor::add_collider(world.registry(), world.assets, world.history, second,
                                 ColliderShapeKind::Box));
    CHECK_FALSE(status(second).has_value());
    CHECK(editor::physics_status_message(world.registry(), second) ==
          aurore::world::physics_ineligibility_message(
              aurore::world::PhysicsIneligibility::HasCharacterController));
}

TEST_CASE("the character outline is an upright capsule on the feet",
          "[editor][character][collider_outline]") {
    const CharacterController controller{};
    const Vec3 feet{2.0F, -1.0F, 3.0F};
    const std::vector<WorldSegment> segments = editor::character_outline_segments(controller, feet);
    REQUIRE(segments.size() == static_cast<std::size_t>(editor::kCapsuleSegmentCount));

    float lowest = std::numeric_limits<float>::max();
    float highest = std::numeric_limits<float>::lowest();
    float widest = 0.0F;
    for (const WorldSegment& segment : segments) {
        for (const Vec3& point : {segment.a, segment.b}) {
            // Every point is on the capsule's surface.
            CHECK(distance_to_axis(point, feet, controller) == Approx(controller.radius));
            lowest = std::min(lowest, point.y);
            highest = std::max(highest, point.y);
            widest = std::max(widest, std::abs(point.x - feet.x));
        }
    }
    CHECK(lowest == Approx(feet.y));
    CHECK(highest == Approx(feet.y + controller.height));
    CHECK(widest == Approx(controller.radius));

    // No segment is degenerate.
    for (const WorldSegment& segment : segments) {
        const Vec3 d = segment.b - segment.a;
        CHECK(glm::length(d) > 0.0F);
    }
}

TEST_CASE("an invalid character or feet draws no outline",
          "[editor][character][collider_outline]") {
    const Vec3 origin{0.0F};
    const auto capsule = [](float radius, float height) {
        CharacterController controller{};
        controller.radius = radius;
        controller.height = height;
        return controller;
    };
    const auto outline = [](const CharacterController& controller, const Vec3& feet) {
        return editor::character_outline_segments(controller, feet);
    };
    CHECK(outline(capsule(0.0F, 1.8F), origin).empty());
    CHECK(outline(capsule(kNaN, 1.8F), origin).empty());
    CHECK(outline(capsule(0.5F, 0.9F), origin).empty());
    CHECK(outline(capsule(0.3F, kInf), origin).empty());
    CHECK(outline(CharacterController{}, Vec3{kNaN, 0.0F, 0.0F}).empty());
    // A height of exactly twice the radius is a sphere, still drawn.
    CHECK_FALSE(outline(capsule(0.5F, 1.0F), origin).empty());
}
