#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "../editor/demo_color.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/entity_name.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/selection_state.hpp"

using aurore::core::AssetId;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::EntityGuid;
using aurore::ecs::kNullEntity;
using aurore::ecs::Name;
using aurore::editor::DemoColor;
using aurore::editor::EditHistory;
using aurore::editor::EditHistoryLimits;
using aurore::editor::parent_slot;
using aurore::editor::ParentSlot;
using aurore::editor::SelectionState;
using aurore::scene_io::Scene;
using aurore::world::Children;
using aurore::world::MeshRenderer;
using aurore::world::Parent;
using aurore::world::Transform;

namespace {

struct World {
    Scene scene;
    SelectionState selection;
    EditHistory history;

    explicit World(EditHistoryLimits limits = {}) : history(limits) {}

    aurore::ecs::Registry& registry() {
        return scene.registry();
    }
    Entity make(const char* name, Entity parent = kNullEntity) {
        const Entity entity = aurore::editor::create_entity(scene, parent);
        if (name != nullptr) {
            registry().emplace<Name>(entity, Name{.value = name});
        }
        return entity;
    }
    std::vector<Entity> children(Entity entity) {
        return registry().has<Children>(entity) ? registry().get<Children>(entity).children
                                                : std::vector<Entity>{};
    }
    std::size_t entity_count() {
        std::size_t count = 0;
        for (auto [entity, transform] : aurore::ecs::View<Transform>(registry())) {
            (void)entity;
            (void)transform;
            ++count;
        }
        return count;
    }
    bool undo() {
        return history.undo(scene, selection);
    }
    bool redo() {
        return history.redo(scene, selection);
    }
    void set_x(Entity entity, float x) {
        registry().get<Transform>(entity).position.x = x;
    }
    // Applies an x change and records it as a finished edit.
    void edit_x(Entity entity, float x) {
        const Transform before = registry().get<Transform>(entity);
        set_x(entity, x);
        history.record_transform(entity, before, registry().get<Transform>(entity));
    }
    float x(Entity entity) {
        return registry().get<Transform>(entity).position.x;
    }
};

} // namespace

TEST_CASE("Transform edits undo and redo in strict linear order and select the entity",
          "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    const Entity b = world.make("B");
    world.edit_x(a, 1.0F);
    world.edit_x(b, 2.0F);
    world.edit_x(a, 3.0F);
    REQUIRE(world.history.undo_count() == 3);

    REQUIRE(world.undo());
    CHECK(world.x(a) == 1.0F);
    CHECK(world.selection.selected(world.registry()) == a);
    REQUIRE(world.undo());
    CHECK(world.x(b) == 0.0F);
    CHECK(world.selection.selected(world.registry()) == b);
    REQUIRE(world.undo());
    CHECK(world.x(a) == 0.0F);
    CHECK_FALSE(world.undo()); // nothing left, nothing changes
    CHECK(world.x(a) == 0.0F);

    REQUIRE(world.redo());
    CHECK(world.x(a) == 1.0F);
    REQUIRE(world.redo());
    CHECK(world.x(b) == 2.0F);
    REQUIRE(world.redo());
    CHECK(world.x(a) == 3.0F);
    CHECK_FALSE(world.redo());
    CHECK(world.history.undo_count() == 3);
    CHECK(world.history.redo_count() == 0);
}

TEST_CASE("A new edit after an undo clears the redo branch", "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    world.edit_x(a, 1.0F);
    world.edit_x(a, 2.0F);
    REQUIRE(world.undo());
    REQUIRE(world.history.can_redo());

    world.edit_x(a, 5.0F);

    CHECK_FALSE(world.history.can_redo());
    CHECK_FALSE(world.redo());
    CHECK(world.history.undo_count() == 2);
    REQUIRE(world.undo());
    CHECK(world.x(a) == 1.0F); // the abandoned 2.0 edit is gone, not replayed
}

TEST_CASE("An edit that changes nothing records nothing", "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    const Transform same = world.registry().get<Transform>(a);

    world.history.record_transform(a, same, same);
    world.history.record_exact_transform(a, same, same);
    world.history.record_name(a, std::string("A"), std::string("A"));
    world.history.record_reparent(a, ParentSlot{}, ParentSlot{});

    CHECK(world.history.undo_count() == 0);
}

TEST_CASE("Exact transform edits preserve changes smaller than gizmo noise", "[editor][history]") {
    World world;
    const Entity entity = world.make("Precise");
    const Transform before = world.registry().get<Transform>(entity);
    world.set_x(entity, 1.0e-7F);
    const Transform after = world.registry().get<Transform>(entity);
    world.history.record_transform(entity, before, after);
    CHECK_FALSE(world.history.can_undo());
    world.history.record_exact_transform(entity, before, after);
    REQUIRE(world.undo());
    CHECK(world.x(entity) == 0.0F);
    REQUIRE(world.redo());
    CHECK(world.x(entity) == after.position.x);
}

TEST_CASE("The scene is modified away from its saved state only", "[editor][history]") {
    World world(EditHistoryLimits{.max_entries = 3, .max_bytes = 1U << 30U});
    const Entity entity = world.make("a");
    const auto move = [&world, entity](float x) {
        Transform& transform = world.registry().get<Transform>(entity);
        const Transform before = transform;
        transform.position.x = x;
        world.history.record_transform(entity, before, transform);
    };
    CHECK_FALSE(world.history.modified());
    move(1.0F);
    CHECK(world.history.modified());
    REQUIRE(world.undo());
    CHECK_FALSE(world.history.modified());
    REQUIRE(world.redo());
    CHECK(world.history.modified());

    world.history.mark_saved();
    CHECK_FALSE(world.history.modified());
    REQUIRE(world.undo());
    CHECK(world.history.modified());
    REQUIRE(world.redo());
    CHECK_FALSE(world.history.modified());

    // Another edit in the place of the undone one is another state.
    REQUIRE(world.undo());
    move(1.0F);
    CHECK(world.history.modified());

    // The saved state leaves the history: no undo reaches it any more.
    world.history.mark_saved();
    for (int i = 2; i < 7; ++i) {
        move(static_cast<float>(i));
    }
    while (world.undo()) {
        CHECK(world.history.modified());
    }
    CHECK(world.history.modified());

    // Saved at the oldest state that is left.
    world.history.mark_saved();
    REQUIRE(world.redo());
    REQUIRE(world.undo());
    CHECK_FALSE(world.history.modified());

    world.history.clear();
    CHECK(world.history.modified()); // a failed replay lost the way back
    auto scene = std::make_unique<Scene>();
    aurore::editor::replace_with_empty_scene(scene, world.selection, world.history);
    CHECK_FALSE(world.history.modified());
}

TEST_CASE("A save in the middle of an environment drag keeps the later part unsaved",
          "[editor][history]") {
    World world;
    using aurore::world::WindSettings;
    WindSettings calm;
    WindSettings breeze = calm;
    breeze.velocity[0] += 1.0F;
    WindSettings storm = calm;
    storm.velocity[0] += 2.0F;
    world.history.begin_environment_edit(world.registry());
    world.history.record_wind(calm, breeze);
    world.history.mark_saved();
    world.history.record_wind(breeze, storm);
    CHECK(world.history.undo_count() == 1);
    CHECK(world.history.modified());
}

TEST_CASE("The entry count bound evicts the oldest first and keeps the newest",
          "[editor][history]") {
    World world(EditHistoryLimits{.max_entries = 3, .max_bytes = 1U << 30U});
    const Entity a = world.make("A");
    for (int i = 1; i <= 5; ++i) {
        world.edit_x(a, static_cast<float>(i));
    }

    CHECK(world.history.undo_count() == 3);
    REQUIRE(world.undo());
    REQUIRE(world.undo());
    REQUIRE(world.undo());
    CHECK_FALSE(world.undo());
    CHECK(world.x(a) == 2.0F); // edits 1 and 2 were evicted: the oldest reachable state is 2.0
}

TEST_CASE("The byte bound evicts the oldest first and always keeps the newest",
          "[editor][history]") {
    EditHistory probe;
    probe.record_name(Entity{0, 0}, std::string(100, 'a'), std::string(100, 'b'));
    const std::size_t per_entry = probe.undo_bytes();
    REQUIRE(per_entry > 200);

    SECTION("a bound that fits two entries holds two") {
        World world(
            EditHistoryLimits{.max_entries = 100, .max_bytes = per_entry * 2 + per_entry / 2});
        const Entity a = world.make("A");
        for (char c = 'b'; c <= 'e'; ++c) {
            world.history.record_name(a, std::string(100, static_cast<char>(c - 1)),
                                      std::string(100, c));
        }
        CHECK(world.history.undo_count() == 2);
        CHECK(world.history.undo_bytes() <= per_entry * 2 + per_entry / 2);
    }
    SECTION("an entry larger than the whole bound is still kept alone") {
        World world(EditHistoryLimits{.max_entries = 100, .max_bytes = 1});
        const Entity a = world.make("A");
        world.history.record_name(a, std::string("x"), std::string(100, 'y'));
        world.history.record_name(a, std::string(100, 'y'), std::string(100, 'z'));
        CHECK(world.history.undo_count() == 1);
        CHECK(world.history.undo_bytes() > 1);
    }
}

TEST_CASE("One interaction is one entry and an unchanged interaction is none",
          "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    world.set_x(a, 1.0F);

    world.history.begin_edit<aurore::world::Transform>(world.registry(), a);
    REQUIRE(world.history.edit_open<aurore::world::Transform>());
    for (int i = 2; i <= 40; ++i) { // a drag: many frames, one logical edit
        world.set_x(a, static_cast<float>(i));
    }
    world.history.end_edit<aurore::world::Transform>(world.registry());
    CHECK_FALSE(world.history.edit_open<aurore::world::Transform>());
    REQUIRE(world.history.undo_count() == 1);

    world.history.begin_edit<aurore::world::Transform>(world.registry(), a);
    world.history.end_edit<aurore::world::Transform>(world.registry()); // a click without a change
    CHECK(world.history.undo_count() == 1);

    world.history.begin_edit<aurore::world::Transform>(world.registry(), a);
    world.set_x(a, 99.0F);
    world.history.cancel_edit(); // dropped interaction records nothing
    CHECK(world.history.undo_count() == 1);

    REQUIRE(world.undo());
    CHECK(world.x(a) == 1.0F); // back to where the drag began, not to its first frame
    REQUIRE(world.redo());
    CHECK(world.x(a) == 40.0F);
}

TEST_CASE("Starting an interaction ends the open one, and a deleted target records nothing",
          "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    const Entity b = world.make("B");

    world.history.begin_edit<aurore::world::Transform>(world.registry(), a);
    world.set_x(a, 4.0F);
    world.history.begin_edit<aurore::world::Transform>(world.registry(), b);
    CHECK(world.history.undo_count() == 1); // a's edit was ended by b's begin
    world.set_x(b, 6.0F);
    world.registry().destroy(b);
    world.history.end_edit<aurore::world::Transform>(world.registry());

    CHECK(world.history.undo_count() == 1);
    CHECK_FALSE(world.history.edit_open<aurore::world::Transform>());
}

TEST_CASE("Name edits undo to the previous text or to unnamed", "[editor][history]") {
    World world;
    const Entity a = world.make(nullptr);
    REQUIRE(aurore::editor::set_entity_name(world.registry(), a, "First"));
    world.history.record_name(a, std::nullopt, std::string("First"));
    REQUIRE(aurore::editor::set_entity_name(world.registry(), a, "Second"));
    world.history.record_name(a, std::string("First"), std::string("Second"));

    REQUIRE(world.undo());
    CHECK(world.registry().get<Name>(a).value == "First");
    REQUIRE(world.undo());
    CHECK_FALSE(world.registry().has<Name>(a));
    REQUIRE(world.redo());
    CHECK(world.registry().get<Name>(a).value == "First");
    REQUIRE(world.redo());
    CHECK(world.registry().get<Name>(a).value == "Second");
}

TEST_CASE("Reparent undo restores the parent and the sibling position", "[editor][history]") {
    World world;
    const Entity p = world.make("P");
    const Entity q = world.make("Q");
    const Entity a = world.make("A", p);
    const Entity b = world.make("B", p);
    const Entity c = world.make("C", p);

    const ParentSlot before = parent_slot(world.registry(), a);
    REQUIRE(before.parent == p);
    REQUIRE(before.index == 0);
    world.scene.set_parent(a, q);
    world.history.record_reparent(a, before, parent_slot(world.registry(), a));
    REQUIRE(world.children(p) == std::vector<Entity>{b, c});

    REQUIRE(world.undo());
    CHECK(world.children(p) == std::vector<Entity>{a, b, c}); // back at index 0, not the end
    CHECK(world.children(q).empty());
    CHECK(world.registry().get<Parent>(a).parent == p);
    REQUIRE(world.redo());
    CHECK(world.children(q) == std::vector<Entity>{a});

    SECTION("a child made a root and put back in the middle") {
        const ParentSlot mid = parent_slot(world.registry(), b);
        REQUIRE(mid.index == 0); // a left p, so b is first
        world.scene.clear_parent(b);
        world.history.record_reparent(b, mid, parent_slot(world.registry(), b));
        CHECK_FALSE(world.registry().has<Parent>(b));
        REQUIRE(world.undo());
        CHECK(world.children(p) == std::vector<Entity>{b, c});
    }
}

TEST_CASE("Create undoes to nothing and redo recreates it with the same parent and position",
          "[editor][history]") {
    World world;
    const Entity p = world.make("P");
    const Entity first = world.make("First", p);
    const Entity created = world.history.create(world.scene, world.selection, p);
    const EntityGuid guid = world.registry().get<EntityGuid>(created);
    REQUIRE(world.children(p) == std::vector<Entity>{first, created});
    CHECK(world.selection.selected(world.registry()) == created);

    REQUIRE(world.undo());
    CHECK_FALSE(world.registry().valid(created));
    CHECK(world.registry().find(guid) == kNullEntity);
    CHECK(world.children(p) == std::vector<Entity>{first});
    CHECK(world.selection.selected(world.registry()) == kNullEntity);

    REQUIRE(world.redo());
    const Entity recreated = world.selection.selected(world.registry());
    CHECK(recreated != kNullEntity);
    CHECK(recreated != created); // a new handle
    CHECK(world.registry().find(guid) == recreated);
    CHECK(world.children(p) == std::vector<Entity>{first, recreated});
    CHECK(world.registry().has<Transform>(recreated));
}

TEST_CASE("Entries recorded before a recreation follow the entity to its new handle",
          "[editor][history]") {
    World world;
    const Entity created = world.history.create(world.scene, world.selection, kNullEntity);
    world.edit_x(created, 5.0F);
    REQUIRE(world.undo());
    REQUIRE(world.undo()); // the entity is gone
    REQUIRE_FALSE(world.registry().valid(created));

    REQUIRE(world.redo()); // recreated under a new handle
    const Entity recreated = world.selection.selected(world.registry());
    REQUIRE(recreated != created);
    REQUIRE(world.redo()); // the transform edit, recorded against the old handle

    CHECK(world.x(recreated) == 5.0F);
    CHECK(world.selection.selected(world.registry()) == recreated);
}

TEST_CASE("A mesh edit keeps its asset and sub-mesh across delete undo and handle remapping",
          "[editor][history]") {
    World world;
    const Entity entity = world.make("Mesh");
    const MeshRenderer before{.mesh = AssetId::generate(), .first_index = 3};
    const MeshRenderer after{.mesh = AssetId::generate(), .first_index = 9};
    auto& mesh = world.registry().emplace<MeshRenderer>(entity, before);
    world.history.record_mesh_renderer(entity, before, mesh);
    CHECK_FALSE(world.history.can_undo());
    mesh = after;
    world.history.record_mesh_renderer(entity, before, mesh);
    REQUIRE(world.history.erase(world.scene, world.selection, entity));
    REQUIRE(world.undo());
    const Entity restored = world.selection.selected(world.registry());
    REQUIRE(restored != entity);
    REQUIRE(world.registry().has<MeshRenderer>(restored));
    REQUIRE(world.undo());
    CHECK(world.registry().get<MeshRenderer>(restored).mesh == before.mesh);
    CHECK(world.registry().get<MeshRenderer>(restored).first_index == before.first_index);
    REQUIRE(world.redo());
    CHECK(world.registry().get<MeshRenderer>(restored).mesh == after.mesh);
    CHECK(world.registry().get<MeshRenderer>(restored).first_index == after.first_index);
}

TEST_CASE("Finishing a scrub before a command keeps their undo steps separate",
          "[editor][history]") {
    World world;
    const Entity entity = world.make("Scrub");
    world.history.begin_edit<aurore::world::Transform>(world.registry(), entity);
    world.set_x(entity, 5.0F);
    world.history.finish_interactions(world.registry());
    CHECK_FALSE(world.history.edit_open<aurore::world::Transform>());
    world.edit_x(entity, 9.0F);
    REQUIRE(world.history.undo_count() == 2);
    REQUIRE(world.undo());
    CHECK(world.x(entity) == 5.0F);
    REQUIRE(world.undo());
    CHECK(world.x(entity) == 0.0F);
}

TEST_CASE("Delete undo restores components, parent, sibling order and children under a new handle",
          "[editor][history]") {
    World world;
    const Entity p = world.make("P");
    const Entity a = world.make("A", p);
    const Entity b = world.make("B", p);
    const Entity c = world.make("C", p);
    const Entity b1 = world.make("B1", b);
    const Entity b2 = world.make("B2", b);
    const AssetId mesh = AssetId::generate();
    world.registry().emplace<MeshRenderer>(b, MeshRenderer{.mesh = mesh, .first_index = 3});
    world.registry().emplace<DemoColor>(b, DemoColor{.r = 0.25F, .g = 0.5F, .b = 0.75F});
    world.set_x(b, 7.0F);

    REQUIRE(world.history.erase(world.scene, world.selection, b));
    CHECK_FALSE(world.registry().valid(b));
    CHECK(world.children(p) == std::vector<Entity>{a, c, b1, b2}); // children moved up

    REQUIRE(world.undo());
    const Entity restored = world.selection.selected(world.registry());
    REQUIRE(world.registry().valid(restored));
    CHECK(restored != b);
    CHECK(world.children(p) == std::vector<Entity>{a, restored, c});
    CHECK(world.children(restored) == std::vector<Entity>{b1, b2});
    CHECK(world.registry().get<Parent>(b1).parent == restored);
    CHECK(world.registry().get<Name>(restored).value == "B");
    CHECK(world.x(restored) == 7.0F);
    CHECK(world.registry().get<MeshRenderer>(restored).mesh == mesh);
    CHECK(world.registry().get<MeshRenderer>(restored).first_index == 3);
    CHECK(world.registry().get<DemoColor>(restored).g == 0.5F);

    REQUIRE(world.redo()); // deleted again
    CHECK_FALSE(world.registry().valid(restored));
    CHECK(world.children(p) == std::vector<Entity>{a, c, b1, b2});
}

TEST_CASE("Deleting a root restores it as a root with its children in order", "[editor][history]") {
    World world;
    const Entity root = world.make("Root");
    const Entity x = world.make("X", root);
    const Entity y = world.make("Y", root);

    REQUIRE(world.history.erase(world.scene, world.selection, root));
    CHECK_FALSE(world.registry().has<Parent>(x));
    CHECK_FALSE(world.registry().has<Parent>(y));

    REQUIRE(world.undo());
    const Entity restored = world.selection.selected(world.registry());
    CHECK_FALSE(world.registry().has<Parent>(restored));
    CHECK(world.children(restored) == std::vector<Entity>{x, y});
}

TEST_CASE("Handle rewrite survives slot reuse between the delete and its undo",
          "[editor][history]") {
    World world;
    const Entity p = world.make("P");
    const Entity victim = world.make("Victim", p);
    const EntityGuid guid = world.registry().get<EntityGuid>(victim);
    world.edit_x(victim, 8.0F); // an older entry that names the victim

    REQUIRE(world.history.erase(world.scene, world.selection, victim));
    const Entity squatter = world.history.create(world.scene, world.selection, kNullEntity);
    REQUIRE(squatter.index == victim.index); // the freed slot is reused by a new entity
    REQUIRE(squatter != victim);
    CHECK(world.registry().find(guid) == kNullEntity);
    world.edit_x(squatter, 123.0F);

    REQUIRE(world.undo()); // squatter's edit
    REQUIRE(world.undo()); // squatter created
    REQUIRE_FALSE(world.registry().valid(squatter));
    REQUIRE(world.undo()); // victim restored
    const Entity restored = world.selection.selected(world.registry());
    REQUIRE(world.registry().valid(restored));
    CHECK(world.registry().find(guid) == restored);

    REQUIRE(world.undo()); // the old edit must land on the restored victim, nothing else
    CHECK(world.x(restored) == 0.0F);
    CHECK(world.selection.selected(world.registry()) == restored);
    CHECK(world.registry().get<Name>(restored).value == "Victim");
    CHECK_FALSE(world.undo());
}

TEST_CASE("Duplicate undo removes the copied subtree and redo restores it", "[editor][history]") {
    World world;
    const Entity p = world.make("P");
    const Entity c = world.make("C", p);
    const std::size_t original_count = world.entity_count();

    const Entity copy = world.history.duplicate(world.scene, world.selection, p);
    REQUIRE(copy != kNullEntity);
    REQUIRE(world.entity_count() == original_count * 2);
    REQUIRE(world.children(copy).size() == 1);
    const Entity copy_child = world.children(copy)[0];
    const EntityGuid copy_guid = world.registry().get<EntityGuid>(copy);
    const EntityGuid child_guid = world.registry().get<EntityGuid>(copy_child);
    CHECK(copy_guid != world.registry().get<EntityGuid>(p));
    CHECK(child_guid != world.registry().get<EntityGuid>(c));
    world.edit_x(copy_child, 9.0F);

    REQUIRE(world.undo()); // the edit on the copy's child
    REQUIRE(world.undo()); // the whole copy
    CHECK(world.entity_count() == original_count);
    CHECK_FALSE(world.registry().valid(copy));
    CHECK_FALSE(world.registry().valid(copy_child));
    CHECK(world.registry().find(copy_guid) == kNullEntity);
    CHECK(world.registry().find(child_guid) == kNullEntity);
    CHECK(world.selection.selected(world.registry()) == kNullEntity);

    REQUIRE(world.redo());
    const Entity recopy = world.selection.selected(world.registry());
    REQUIRE(world.entity_count() == original_count * 2);
    CHECK(world.registry().get<Name>(recopy).value == "P (Copy)");
    REQUIRE(world.children(recopy).size() == 1);
    const Entity recopy_child = world.children(recopy)[0];
    CHECK(world.registry().find(copy_guid) == recopy);
    CHECK(world.registry().find(child_guid) == recopy_child);
    REQUIRE(world.redo()); // the edit recorded against the old copy child
    CHECK(world.x(recopy_child) == 9.0F);
}

TEST_CASE("Inserting a captured subtree gives it new identities that redo preserves",
          "[editor][history][guid]") {
    World world;
    const Entity source = world.make("Source");
    const auto snapshot = aurore::editor::capture_subtree(world.registry(), source);
    const Entity inserted =
        world.history.insert_subtree(world.scene, world.selection, snapshot, kNullEntity);
    REQUIRE(world.registry().valid(inserted));
    const EntityGuid guid = world.registry().get<EntityGuid>(inserted);
    CHECK(guid != snapshot.guid);
    REQUIRE(world.undo());
    CHECK(world.registry().find(guid) == kNullEntity);
    REQUIRE(world.redo());
    CHECK(world.registry().find(guid) == world.selection.selected(world.registry()));
    CHECK(world.registry().find(snapshot.guid) == source);
}

TEST_CASE("A conflicting descendant GUID refuses the whole redo before recreating the root",
          "[editor][history][guid]") {
    World world;
    const Entity source = world.make("Source");
    static_cast<void>(world.make("Child", source));
    const Entity copy = world.history.duplicate(world.scene, world.selection, source);
    REQUIRE(world.children(copy).size() == 1);
    const EntityGuid root_guid = world.registry().get<EntityGuid>(copy);
    const EntityGuid child_guid = world.registry().get<EntityGuid>(world.children(copy)[0]);
    REQUIRE(world.undo());
    const Entity conflict = world.registry().create(child_guid);
    CHECK_FALSE(world.redo());
    CHECK(world.registry().find(child_guid) == conflict);
    CHECK(world.registry().find(root_guid) == kNullEntity);
    CHECK_FALSE(world.history.can_redo());
}

TEST_CASE("An entry whose entity is gone logs, clears the history and mutates nothing",
          "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    const Entity b = world.make("B");
    world.edit_x(a, 1.0F);
    world.edit_x(b, 2.0F);
    world.registry().destroy(b); // bypasses the history: an invariant violation

    CHECK_FALSE(world.undo());

    CHECK_FALSE(world.history.can_undo());
    CHECK_FALSE(world.history.can_redo());
    CHECK(world.x(a) == 1.0F); // the older entry was not applied either
}

TEST_CASE("A stale handle whose slot was reused is never edited or selected", "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    world.edit_x(a, 1.0F);
    world.registry().destroy(a);
    const Entity replacement = world.make("Replacement");
    REQUIRE(replacement.index == a.index);
    world.selection.select(world.registry(), replacement);

    CHECK_FALSE(world.undo());

    CHECK(world.x(replacement) == 0.0F);
    CHECK(world.selection.selected(world.registry()) == replacement);
}

TEST_CASE("A reparent entry that would build a cycle is refused", "[editor][history]") {
    World world;
    const Entity p = world.make("P");
    const Entity child = world.make("Child", p);
    // A corrupt entry: undoing puts p under its own descendant.
    world.history.record_reparent(p, ParentSlot{.parent = child, .index = 0}, ParentSlot{});

    CHECK_FALSE(world.undo());

    CHECK(world.registry().get<Parent>(child).parent == p);
    CHECK_FALSE(world.registry().has<Parent>(p));
    CHECK_FALSE(world.history.can_undo());
}

TEST_CASE("Erasing an invalid entity records nothing", "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    world.registry().destroy(a);

    CHECK_FALSE(world.history.erase(world.scene, world.selection, a));
    CHECK_FALSE(world.history.erase(world.scene, world.selection, kNullEntity));
    CHECK(world.history.duplicate(world.scene, world.selection, a) == kNullEntity);
    CHECK(world.history.undo_count() == 0);
}

TEST_CASE("Undo with an open interaction ends it first", "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    world.history.begin_edit<aurore::world::Transform>(world.registry(), a);
    world.set_x(a, 3.0F);

    REQUIRE(world.undo());

    CHECK(world.x(a) == 0.0F);
    CHECK_FALSE(world.history.edit_open<aurore::world::Transform>());
    CHECK(world.history.redo_count() == 1);
}

TEST_CASE("Undoing a create or redoing a delete clears an unrelated selection",
          "[editor][history]") {
    World world;
    const Entity other = world.make("Other");
    const Entity created = world.history.create(world.scene, world.selection, kNullEntity);
    world.selection.select(world.registry(), other);

    REQUIRE(world.undo());
    CHECK_FALSE(world.registry().valid(created));
    CHECK(world.selection.selected(world.registry()) == kNullEntity);

    const Entity victim = world.make("Victim");
    REQUIRE(world.history.erase(world.scene, world.selection, victim));
    REQUIRE(world.undo());
    world.selection.select(world.registry(), other);
    REQUIRE(world.redo()); // the restored victim is deleted again
    CHECK(world.selection.selected(world.registry()) == kNullEntity);
}

TEST_CASE("Undo keeps a group whose entity it changes, and selects any other one alone",
          "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    const Entity b = world.make("B");
    const Entity c = world.make("C");
    world.edit_x(c, 1.0F);
    world.edit_x(a, 1.0F);
    world.selection.select_all(world.registry(), {a, b});

    REQUIRE(world.undo());
    CHECK(world.selection.all(world.registry()).size() == 2);
    CHECK(world.selection.selected(world.registry()) == a);
    REQUIRE(world.undo());
    CHECK(world.selection.all(world.registry()).size() == 1);
    CHECK(world.selection.selected(world.registry()) == c);

    // Only the deleted entity leaves; its undo selects it.
    world.selection.select_all(world.registry(), {a, b, c});
    REQUIRE(world.history.erase(world.scene, world.selection, c));
    CHECK(world.selection.all(world.registry()).size() == 2);
    CHECK(world.selection.selected(world.registry()) == b);
    REQUIRE(world.undo());
    CHECK(world.selection.all(world.registry()).size() == 1);
    CHECK(world.registry().valid(world.selection.selected(world.registry())));
}

TEST_CASE("Structural entries with missing entities log, clear and mutate nothing",
          "[editor][history]") {
    World world;

    SECTION("delete undo with a destroyed child") {
        const Entity p = world.make("P");
        const Entity c = world.make("C", p);
        REQUIRE(world.history.erase(world.scene, world.selection, p));
        const std::size_t before = world.entity_count();
        world.registry().destroy(c); // bypasses the history

        CHECK_FALSE(world.undo());

        CHECK(world.entity_count() == before - 1); // only the direct destroy, nothing restored
        CHECK_FALSE(world.history.can_undo());
    }
    SECTION("delete undo with a destroyed parent slot") {
        const Entity g = world.make("G");
        const Entity p = world.make("P", g);
        REQUIRE(world.history.erase(world.scene, world.selection, p));
        world.registry().destroy(g);
        const std::size_t before = world.entity_count();

        CHECK_FALSE(world.undo());

        CHECK(world.entity_count() == before);
        CHECK_FALSE(world.history.can_undo());
    }
    SECTION("create redo with a destroyed parent slot") {
        const Entity g = world.make("G");
        const Entity created = world.history.create(world.scene, world.selection, g);
        REQUIRE(world.undo());
        REQUIRE_FALSE(world.registry().valid(created));
        world.registry().destroy(g);
        const std::size_t before = world.entity_count();

        CHECK_FALSE(world.redo());

        CHECK(world.entity_count() == before);
        CHECK_FALSE(world.history.can_redo());
        CHECK_FALSE(world.history.can_undo());
    }
}

TEST_CASE("A reparent entry follows a parent that was deleted and restored", "[editor][history]") {
    World world;
    const Entity p = world.make("P");
    const Entity q = world.make("Q");
    const Entity child = world.make("Child", p);
    const ParentSlot before = parent_slot(world.registry(), child);
    world.scene.set_parent(child, q);
    world.history.record_reparent(child, before, parent_slot(world.registry(), child));
    REQUIRE(world.history.erase(world.scene, world.selection, q)); // the target parent goes away

    REQUIRE(world.undo()); // q is back under a new handle
    const Entity restored_q = world.selection.selected(world.registry());
    REQUIRE(restored_q != q);
    REQUIRE(world.undo()); // reparent undone: child back under p
    CHECK(world.registry().get<Parent>(child).parent == p);

    REQUIRE(world.redo()); // the entry's target parent must now be the restored q
    CHECK(world.registry().get<Parent>(child).parent == restored_q);
}

TEST_CASE("A delete entry follows a child that was itself deleted and restored",
          "[editor][history]") {
    World world;
    const Entity p = world.make("P");
    const Entity c1 = world.make("C1", p);
    const Entity c2 = world.make("C2", p);
    REQUIRE(world.history.erase(world.scene, world.selection, p)); // children become roots
    REQUIRE(world.history.erase(world.scene, world.selection, c1));

    REQUIRE(world.undo()); // c1 restored as a root under a new handle
    const Entity restored_c1 = world.selection.selected(world.registry());
    REQUIRE(restored_c1 != c1);
    REQUIRE(world.undo()); // p restored and must adopt the new c1 handle, then c2

    const Entity restored_p = world.selection.selected(world.registry());
    CHECK(world.children(restored_p) == std::vector<Entity>{restored_c1, c2});
}

TEST_CASE("A duplicate entry follows a copied child that was deleted and restored",
          "[editor][history]") {
    World world;
    const Entity p = world.make("P");
    static_cast<void>(world.make("C", p));
    const Entity copy = world.history.duplicate(world.scene, world.selection, p);
    const Entity copy_child = world.children(copy).at(0);
    REQUIRE(world.history.erase(world.scene, world.selection, copy_child));

    REQUIRE(world.undo()); // copy child restored under a new handle
    REQUIRE(world.undo()); // the whole copy removed
    REQUIRE(world.redo()); // the copy recreated: its child gets yet another handle
    const Entity recopy = world.selection.selected(world.registry());
    const Entity recopy_child = world.children(recopy).at(0);

    REQUIRE(world.redo()); // deletes that child: the entry must name it
    CHECK_FALSE(world.registry().valid(recopy_child));
    CHECK(world.children(recopy).empty());
}

TEST_CASE("The byte count follows entries between the stacks and structural edits end redo",
          "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    world.edit_x(a, 1.0F);
    world.edit_x(a, 2.0F);
    const std::size_t two = world.history.undo_bytes();
    REQUIRE(two > 0);

    REQUIRE(world.undo());
    const std::size_t one = world.history.undo_bytes();
    CHECK(one < two);
    REQUIRE(world.redo());
    CHECK(world.history.undo_bytes() == two);

    REQUIRE(world.undo());
    REQUIRE(world.history.can_redo());
    static_cast<void>(world.history.create(world.scene, world.selection, kNullEntity));
    CHECK_FALSE(world.history.can_redo());

    world.history.clear();
    CHECK(world.history.undo_bytes() == 0);
    CHECK_FALSE(world.history.can_undo());
}

TEST_CASE("A redo with a changed open interaction ends the redo branch and does nothing",
          "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    world.edit_x(a, 1.0F);
    REQUIRE(world.undo());
    world.history.begin_edit<aurore::world::Transform>(world.registry(), a);
    world.set_x(a, 7.0F);

    CHECK_FALSE(world.redo());

    CHECK(world.x(a) == 7.0F);
    CHECK_FALSE(world.history.edit_open<aurore::world::Transform>());
    CHECK(world.history.undo_count() == 1); // the interaction became the newest edit
}

TEST_CASE("reparent moves an entity to the end of its new parent and is one undo entry",
          "[editor][history]") {
    World world;
    const Entity p = world.make("P");
    const Entity q = world.make("Q");
    const Entity a = world.make("A", p);
    const Entity b = world.make("B", p);
    const Entity c = world.make("C", p);
    const Entity existing = world.make("Existing", q);

    REQUIRE(world.history.reparent(world.scene, a, q));
    CHECK(world.children(p) == std::vector<Entity>{b, c});
    CHECK(world.children(q) == std::vector<Entity>{existing, a});
    REQUIRE(world.history.undo_count() == 1);

    REQUIRE(world.undo());
    CHECK(world.children(p) == std::vector<Entity>{a, b, c}); // back at its old position
    CHECK(world.children(q) == std::vector<Entity>{existing});

    SECTION("to a root and back") {
        REQUIRE(world.redo());
        REQUIRE(world.history.reparent(world.scene, a, kNullEntity));
        CHECK_FALSE(world.registry().has<Parent>(a));
        REQUIRE(world.undo());
        CHECK(world.registry().get<Parent>(a).parent == q);
    }
    SECTION("dropping an entity on its current last position records nothing new") {
        REQUIRE(world.history.reparent(world.scene, c, p)); // c is already last under p
        CHECK(world.children(p) == std::vector<Entity>{a, b, c});
        // Nothing changed, so nothing was recorded and the redo branch is intact.
        CHECK(world.history.undo_count() == 0);
        CHECK(world.history.redo_count() == 1);
    }
}

TEST_CASE("reparent refuses a cycle, a stale handle and the entity itself", "[editor][history]") {
    World world;
    const Entity grand = world.make("Grand");
    const Entity parent = world.make("Parent", grand);
    const Entity child = world.make("Child", parent);
    const std::size_t before = world.history.undo_count();

    CHECK_FALSE(world.history.reparent(world.scene, grand, child)); // ancestor onto descendant
    CHECK_FALSE(world.history.reparent(world.scene, grand, parent));
    CHECK_FALSE(world.history.reparent(world.scene, parent, parent)); // onto itself
    CHECK_FALSE(world.history.reparent(world.scene, kNullEntity, parent));
    world.registry().destroy(child);
    CHECK_FALSE(world.history.reparent(world.scene, parent, child)); // stale target
    CHECK_FALSE(world.history.reparent(world.scene, child, grand));  // stale entity

    CHECK(world.history.undo_count() == before);
    CHECK_FALSE(world.registry().has<Parent>(grand));
    CHECK(world.registry().get<Parent>(parent).parent == grand);
}

TEST_CASE("A Transform interaction opened with a given before-value records from that value",
          "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    world.set_x(a, 1.0F);
    const Transform widget_start = world.registry().get<Transform>(a);
    world.set_x(a, 2.0F); // the widget already changed it in the frame it was activated

    world.history.begin_edit<aurore::world::Transform>(world.registry(), a, widget_start);
    world.set_x(a, 5.0F);
    world.history.end_edit<aurore::world::Transform>(world.registry());

    REQUIRE(world.history.undo_count() == 1);
    REQUIRE(world.undo());
    CHECK(world.x(a) == 1.0F);
}

namespace {

// A handle-free description of the scene: every entity as "name|parent name|sibling index|x".
// Entities come back under new handles after an undo, so exact restoration is compared by
// content and position, not by handle.
std::vector<std::string> describe(World& world) {
    std::vector<std::string> lines;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(world.registry())) {
        const ParentSlot slot = parent_slot(world.registry(), entity);
        const std::string parent =
            slot.parent == kNullEntity ? "-" : world.registry().get<Name>(slot.parent).value;
        lines.push_back(world.registry().get<Name>(entity).value + "|" + parent + "|" +
                        std::to_string(slot.index) + "|" + std::to_string(transform.position.x));
    }
    std::sort(lines.begin(), lines.end());
    return lines;
}

} // namespace

TEST_CASE("A mixed editing session undoes back to the start and redoes to the end exactly",
          "[editor][history]") {
    World world;
    const Entity p = world.make("P");
    const Entity q = world.make("Q");
    const Entity a = world.make("A", p);
    const Entity b = world.make("B", p);
    const Entity b1 = world.make("B1", b);
    static_cast<void>(b1);
    world.set_x(a, 1.0F);
    const std::vector<std::string> start = describe(world);

    // create, name it, move it
    const Entity created = world.history.create(world.scene, world.selection, q);
    REQUIRE(aurore::editor::set_entity_name(world.registry(), created, "N"));
    world.history.record_name(created, std::nullopt, std::string("N"));
    world.edit_x(created, 4.0F);
    // duplicate a subtree, edit the copy's child
    const Entity copy = world.history.duplicate(world.scene, world.selection, b);
    world.edit_x(world.children(copy).at(0), 8.0F);
    // delete a parent whose children move up, reparent, edit a transform
    REQUIRE(world.history.erase(world.scene, world.selection, b));
    REQUIRE(world.history.reparent(world.scene, a, q));
    world.edit_x(a, 2.0F);
    const std::vector<std::string> end = describe(world);
    REQUIRE(end != start);
    const std::size_t steps = world.history.undo_count();
    REQUIRE(steps == 8);

    for (std::size_t i = 0; i < steps; ++i) {
        REQUIRE(world.undo());
    }
    CHECK(describe(world) == start);
    CHECK_FALSE(world.undo());

    for (std::size_t i = 0; i < steps; ++i) {
        REQUIRE(world.redo());
    }
    CHECK(describe(world) == end);

    for (std::size_t i = 0; i < steps; ++i) {
        REQUIRE(world.undo());
    }
    CHECK(describe(world) == start); // a second round trip, through recreated handles
}

TEST_CASE("Float noise is not an edit but a real change is", "[editor][history]") {
    World world;
    const Entity a = world.make("A");
    const Transform before = world.registry().get<Transform>(a);

    Transform noisy = before;
    noisy.position.x += 1.0e-7F; // a few ulp, as a gizmo decomposition can produce
    noisy.scale.y += 1.0e-7F;
    noisy.rotation = -before.rotation; // the same rotation, negated
    world.history.record_transform(a, before, noisy);
    CHECK(world.history.undo_count() == 0);

    Transform moved = before;
    moved.position.x += 1.0e-3F; // below what the Inspector shows, still a deliberate edit
    world.history.record_transform(a, before, moved);
    CHECK(world.history.undo_count() == 1);
}

namespace {

using aurore::world::Light;
using aurore::world::LightType;

Entity make_light(World& world, LightType type = LightType::Point) {
    return world.history.create_light(world.scene, world.selection, kNullEntity, type);
}

Light& light_of(World& world, Entity entity) {
    return world.registry().get<Light>(entity);
}

} // namespace

TEST_CASE("create_light is one entry: undo removes the light, redo restores it exactly",
          "[editor][history][lights]") {
    World world;
    const Entity lamp = make_light(world);
    REQUIRE(lamp != kNullEntity);
    CHECK(world.history.undo_count() == 1);
    CHECK(world.selection.selected(world.registry()) == lamp);
    light_of(world, lamp).intensity = 9.0F; // not recorded: the snapshot is of creation time

    REQUIRE(world.undo());
    CHECK(world.entity_count() == 0);
    CHECK(world.selection.selected(world.registry()) == kNullEntity);

    REQUIRE(world.redo());
    REQUIRE(world.entity_count() == 1);
    const Entity restored = world.selection.selected(world.registry());
    REQUIRE(restored != kNullEntity);
    REQUIRE(world.registry().has<Light>(restored));
    CHECK(light_of(world, restored).type == LightType::Point);
    CHECK(light_of(world, restored).intensity ==
          aurore::world::default_light(LightType::Point).intensity);
    CHECK(world.registry().get<Name>(restored).value == "Point Light");
}

TEST_CASE("A Light edit undoes and redoes the exact before and after values",
          "[editor][history][lights]") {
    World world;
    const Entity lamp = make_light(world);
    const Light before = light_of(world, lamp);
    Light after = before;
    after.intensity = 12.5F;
    after.color = {0.2F, 0.4F, 0.6F};
    after.range = 7.25F;
    light_of(world, lamp) = after;
    world.history.record_light(lamp, before, after);
    REQUIRE(world.history.undo_count() == 2);

    world.selection.clear();
    REQUIRE(world.undo());
    CHECK(light_of(world, lamp).intensity == before.intensity);
    CHECK(light_of(world, lamp).color == before.color);
    CHECK(light_of(world, lamp).range == before.range);
    CHECK(world.selection.selected(world.registry()) == lamp); // follows the edited entity

    REQUIRE(world.redo());
    CHECK(light_of(world, lamp).intensity == 12.5F);
    CHECK(light_of(world, lamp).color == after.color);
    CHECK(light_of(world, lamp).range == 7.25F);
}

TEST_CASE("One Light interaction is one entry and an unchanged one is none",
          "[editor][history][lights]") {
    World world;
    const Entity lamp = make_light(world);
    const std::size_t base = world.history.undo_count();
    const float original = light_of(world, lamp).intensity;

    // A drag: many frames of change, one entry holding the value from before the first frame.
    world.history.begin_edit<aurore::world::Light>(world.registry(), lamp);
    CHECK(world.history.edit_open<aurore::world::Light>());
    for (const float value : {1.0F, 2.0F, 3.0F, 4.0F}) {
        light_of(world, lamp).intensity = value;
    }
    world.history.end_edit<aurore::world::Light>(world.registry());
    CHECK_FALSE(world.history.edit_open<aurore::world::Light>());
    REQUIRE(world.history.undo_count() == base + 1);

    // A press without a change records nothing.
    world.history.begin_edit<aurore::world::Light>(world.registry(), lamp);
    world.history.end_edit<aurore::world::Light>(world.registry());
    CHECK(world.history.undo_count() == base + 1);

    // A cancelled interaction records nothing either.
    world.history.begin_edit<aurore::world::Light>(world.registry(), lamp);
    light_of(world, lamp).intensity = 50.0F;
    world.history.cancel_edit();
    world.history.end_edit<aurore::world::Light>(world.registry());
    CHECK(world.history.undo_count() == base + 1);
    light_of(world, lamp).intensity = 4.0F;

    REQUIRE(world.undo());
    CHECK(light_of(world, lamp).intensity == original); // the whole drag at once
    REQUIRE(world.redo());
    CHECK(light_of(world, lamp).intensity == 4.0F);
}

TEST_CASE("A Light interaction opened with a given before-value records from that value",
          "[editor][history][lights]") {
    World world;
    const Entity lamp = make_light(world);
    const Light original = light_of(world, lamp);

    // The widget already changed the value in the frame it was activated.
    Light changed = original;
    changed.cast_shadows = !original.cast_shadows;
    light_of(world, lamp) = changed;
    world.history.begin_edit<aurore::world::Light>(world.registry(), lamp, original);
    world.history.end_edit<aurore::world::Light>(world.registry());

    REQUIRE(world.undo());
    CHECK(light_of(world, lamp).cast_shadows == original.cast_shadows);
}

TEST_CASE("Beginning a Light or a Transform interaction ends the open one of the other kind",
          "[editor][history][lights]") {
    World world;
    const Entity lamp = make_light(world);
    const std::size_t base = world.history.undo_count();
    const float start_x = world.x(lamp);

    world.history.begin_edit<aurore::world::Transform>(world.registry(), lamp);
    world.set_x(lamp, 3.0F);
    world.history.begin_edit<aurore::world::Light>(world.registry(),
                                                   lamp); // ends the transform interaction
    CHECK_FALSE(world.history.edit_open<aurore::world::Transform>());
    CHECK(world.history.edit_open<aurore::world::Light>());
    CHECK(world.history.undo_count() == base + 1);
    light_of(world, lamp).intensity = 8.0F;

    world.history.begin_edit<aurore::world::Transform>(world.registry(),
                                                       lamp); // ends the light interaction
    CHECK_FALSE(world.history.edit_open<aurore::world::Light>());
    CHECK(world.history.undo_count() == base + 2);
    world.history.end_edit<aurore::world::Transform>(world.registry());

    REQUIRE(world.undo());
    CHECK(light_of(world, lamp).intensity ==
          aurore::world::default_light(LightType::Point).intensity);
    CHECK(world.x(lamp) == 3.0F);
    REQUIRE(world.undo());
    CHECK(world.x(lamp) == start_x);
}

TEST_CASE("Undo ends an open Light interaction first and a deleted target records nothing",
          "[editor][history][lights]") {
    World world;
    const Entity lamp = make_light(world);
    const Entity other = make_light(world);

    world.history.begin_edit<aurore::world::Light>(world.registry(), lamp);
    light_of(world, lamp).intensity = 5.0F;
    REQUIRE(world.undo()); // the open drag becomes the newest entry and is undone
    CHECK_FALSE(world.history.edit_open<aurore::world::Light>());
    CHECK(light_of(world, lamp).intensity ==
          aurore::world::default_light(LightType::Point).intensity);

    world.history.begin_edit<aurore::world::Light>(world.registry(), other);
    light_of(world, other).intensity = 5.0F;
    const std::size_t entries = world.history.undo_count();
    world.registry().destroy(other);
    world.history.end_edit<aurore::world::Light>(world.registry());
    CHECK(world.history.undo_count() == entries);
}

TEST_CASE("A Light entry follows its entity through a delete and its undo",
          "[editor][history][lights]") {
    World world;
    const Entity lamp = make_light(world);
    const Light before = light_of(world, lamp);
    Light after = before;
    after.intensity = 33.0F;
    light_of(world, lamp) = after;
    world.history.record_light(lamp, before, after);
    REQUIRE(world.history.erase(world.scene, world.selection, lamp));

    REQUIRE(world.undo()); // restores the light under a new handle, with the edited value
    const Entity restored = world.selection.selected(world.registry());
    REQUIRE(restored != kNullEntity);
    CHECK(light_of(world, restored).intensity == 33.0F);

    REQUIRE(world.undo()); // the Light edit must reach the recreated entity
    CHECK(light_of(world, restored).intensity == before.intensity);
    REQUIRE(world.redo());
    CHECK(light_of(world, restored).intensity == 33.0F);
}

TEST_CASE("A Light entry whose component is gone logs, clears the history and mutates nothing",
          "[editor][history][lights]") {
    World world;
    const Entity lamp = make_light(world);
    const Light before = light_of(world, lamp);
    Light after = before;
    after.intensity = 2.0F;
    light_of(world, lamp) = after;
    world.history.record_light(lamp, before, after);

    world.registry().remove<Light>(lamp);
    CHECK_FALSE(world.undo());
    CHECK(world.history.undo_count() == 0);
    CHECK(world.history.redo_count() == 0);
    CHECK_FALSE(world.registry().has<Light>(lamp));
}

namespace {

using aurore::assets::MaterialAsset;
using aurore::editor::MaterialApplier;
using aurore::world::MaterialRef;

// The resident materials as the history sees them: values by id, with a switch that makes the
// next applies fail (a texture that cannot be resolved, a full table).
struct FakeMaterialStore final : MaterialApplier {
    std::unordered_map<AssetId, MaterialAsset> values;
    bool fail = false;
    int applies = 0;

    bool apply(const AssetId& material, const MaterialAsset& next) override {
        ++applies;
        if (fail || !values.contains(material)) {
            return false;
        }
        values[material] = next;
        return true;
    }
    std::optional<MaterialAsset> current(const AssetId& material) const override {
        const auto found = values.find(material);
        return found == values.end() ? std::nullopt : std::optional<MaterialAsset>(found->second);
    }
};

MaterialAsset with_roughness(float roughness) {
    MaterialAsset material;
    material.roughness_factor = roughness;
    return material;
}

struct MaterialWorld : World {
    FakeMaterialStore store;
    AssetId rock = AssetId::generate();
    AssetId wood = AssetId::generate();

    explicit MaterialWorld(EditHistoryLimits limits = {}) : World(limits) {
        store.values[rock] = with_roughness(0.25F);
        store.values[wood] = with_roughness(0.75F);
        history.set_material_applier(&store);
    }
    // Applies an assignment to the entity and records it, like assign_material does.
    void assign(Entity entity, const AssetId& material) {
        const AssetId before = registry().has<MaterialRef>(entity)
                                   ? registry().get<MaterialRef>(entity).material
                                   : AssetId::null();
        if (material.is_null()) {
            registry().remove<MaterialRef>(entity);
        } else if (registry().has<MaterialRef>(entity)) {
            registry().get<MaterialRef>(entity).material = material;
        } else {
            registry().emplace<MaterialRef>(entity, MaterialRef{.material = material});
        }
        history.record_material_assignment(entity, before, material);
    }
    AssetId assigned(Entity entity) {
        return registry().has<MaterialRef>(entity) ? registry().get<MaterialRef>(entity).material
                                                   : AssetId::null();
    }
    float roughness(const AssetId& material) {
        return store.values.at(material).roughness_factor;
    }
};

} // namespace

TEST_CASE("A material assignment undoes and redoes exactly, including presence of the component",
          "[editor][history][material]") {
    MaterialWorld world;
    const Entity a = world.make("A");
    world.registry().emplace<MeshRenderer>(a, MeshRenderer{});

    world.assign(a, world.rock);
    world.assign(a, world.wood);
    world.assign(a, AssetId::null());
    REQUIRE(world.history.undo_count() == 3);

    REQUIRE(world.undo());
    CHECK(world.assigned(a) == world.wood);
    CHECK(world.selection.selected(world.registry()) == a);
    REQUIRE(world.undo());
    CHECK(world.assigned(a) == world.rock);
    REQUIRE(world.undo());
    CHECK_FALSE(world.registry().has<MaterialRef>(a)); // back to no component at all
    CHECK_FALSE(world.undo());

    REQUIRE(world.redo());
    CHECK(world.assigned(a) == world.rock);
    REQUIRE(world.redo());
    CHECK(world.assigned(a) == world.wood);
    REQUIRE(world.redo());
    CHECK_FALSE(world.registry().has<MaterialRef>(a));
    // The store was never touched by assignments.
    CHECK(world.store.applies == 0);
}

TEST_CASE("Material edits that change nothing record nothing", "[editor][history][material]") {
    MaterialWorld world;
    const Entity a = world.make("A");

    world.history.record_material_assignment(a, world.rock, world.rock);
    world.history.record_material_assignment(a, AssetId::null(), AssetId::null());
    world.history.record_material(world.rock, with_roughness(0.5F), with_roughness(0.5F));

    CHECK(world.history.undo_count() == 0);
}

TEST_CASE("A material edit undoes and redoes the exact values through the applier",
          "[editor][history][material]") {
    MaterialWorld world;
    const MaterialAsset original = world.store.values.at(world.rock);
    MaterialAsset edited = original;
    edited.roughness_factor = 0.9F;
    edited.textures[1] = AssetId::generate();
    world.store.values[world.rock] = edited;
    world.history.record_material(world.rock, original, edited);
    // No entity is involved: the selection is left alone.
    CHECK(world.selection.selected(world.registry()) == kNullEntity);

    REQUIRE(world.undo());
    CHECK(world.store.values.at(world.rock) == original);
    REQUIRE(world.redo());
    CHECK(world.store.values.at(world.rock) == edited);
    CHECK(world.selection.selected(world.registry()) == kNullEntity);
}

TEST_CASE("One material interaction is one entry and an unchanged one is none",
          "[editor][history][material]") {
    MaterialWorld world;
    world.store.values[world.rock] = with_roughness(0.1F);

    world.history.begin_edit<aurore::assets::MaterialAsset>(world.registry(), world.rock);
    REQUIRE(world.history.edit_open<aurore::assets::MaterialAsset>());
    for (int i = 1; i <= 40; ++i) { // a slider drag: many frames, one logical edit
        world.store.values[world.rock] = with_roughness(0.1F + 0.01F * static_cast<float>(i));
    }
    world.history.end_edit<aurore::assets::MaterialAsset>(world.registry());
    CHECK_FALSE(world.history.edit_open<aurore::assets::MaterialAsset>());
    REQUIRE(world.history.undo_count() == 1);

    world.history.begin_edit<aurore::assets::MaterialAsset>(world.registry(), world.rock);
    world.history.end_edit<aurore::assets::MaterialAsset>(
        world.registry()); // a click without a change
    CHECK(world.history.undo_count() == 1);

    world.history.begin_edit<aurore::assets::MaterialAsset>(world.registry(), world.rock);
    world.store.values[world.rock] = with_roughness(0.99F);
    world.history.cancel_edit(); // a dropped interaction records nothing
    CHECK(world.history.undo_count() == 1);

    world.store.values[world.rock] = with_roughness(0.5F); // restore the drag's end value
    world.store.values[world.rock] = with_roughness(0.1F + 0.01F * 40.0F);
    REQUIRE(world.undo());
    CHECK(world.roughness(world.rock) == 0.1F); // where the drag began, not its first frame
    REQUIRE(world.redo());
    CHECK(world.roughness(world.rock) == 0.1F + 0.01F * 40.0F);
}

TEST_CASE("A material interaction opened with a given before-value records from that value",
          "[editor][history][material]") {
    MaterialWorld world;
    // The widget already changed the material this frame before the interaction opened.
    world.store.values[world.rock] = with_roughness(0.6F);
    world.history.begin_edit<aurore::assets::MaterialAsset>(world.registry(), world.rock,
                                                            with_roughness(0.25F));
    world.history.end_edit<aurore::assets::MaterialAsset>(world.registry());

    REQUIRE(world.history.undo_count() == 1);
    REQUIRE(world.undo());
    CHECK(world.roughness(world.rock) == 0.25F);
}

TEST_CASE("Beginning a material, Light or Transform interaction ends the open one of any kind",
          "[editor][history][material]") {
    MaterialWorld world;
    const Entity a = world.make("A");

    world.history.begin_edit<aurore::world::Transform>(world.registry(), a);
    world.set_x(a, 3.0F);
    world.history.begin_edit<aurore::assets::MaterialAsset>(world.registry(), world.rock);
    CHECK(world.history.undo_count() == 1); // the transform interaction ended
    CHECK_FALSE(world.history.edit_open<aurore::world::Transform>());

    world.store.values[world.rock] = with_roughness(0.9F);
    world.history.begin_edit<aurore::world::Transform>(world.registry(), a);
    CHECK(world.history.undo_count() == 2); // the material interaction ended
    CHECK_FALSE(world.history.edit_open<aurore::assets::MaterialAsset>());

    world.registry().emplace<aurore::world::Light>(a, aurore::world::Light{});
    world.store.values[world.rock] = with_roughness(0.4F);
    world.history.begin_edit<aurore::assets::MaterialAsset>(world.registry(), world.rock);
    world.store.values[world.rock] = with_roughness(0.45F);
    world.history.begin_edit<aurore::world::Light>(world.registry(), a);
    CHECK(world.history.undo_count() == 3);
    CHECK_FALSE(world.history.edit_open<aurore::assets::MaterialAsset>());
}

TEST_CASE("Undo ends an open material interaction first", "[editor][history][material]") {
    MaterialWorld world;
    world.history.begin_edit<aurore::assets::MaterialAsset>(world.registry(), world.rock);
    world.store.values[world.rock] = with_roughness(0.8F);

    REQUIRE(world.undo()); // ends the interaction (one entry) and replays it backwards

    CHECK(world.roughness(world.rock) == 0.25F);
    CHECK(world.history.redo_count() == 1);
    CHECK_FALSE(world.history.edit_open<aurore::assets::MaterialAsset>());
}

TEST_CASE("A material edit that cannot be applied logs, clears the history and changes nothing",
          "[editor][history][material]") {
    MaterialWorld world;
    const Entity a = world.make("A");
    world.edit_x(a, 2.0F);
    world.store.values[world.rock] = with_roughness(0.8F);
    world.history.record_material(world.rock, with_roughness(0.25F), with_roughness(0.8F));
    REQUIRE(world.history.undo_count() == 2);

    SECTION("the store refuses the values") {
        world.store.fail = true;
        CHECK_FALSE(world.undo());
    }
    SECTION("the material is no longer resident") {
        world.store.values.erase(world.rock);
        CHECK_FALSE(world.undo());
    }
    SECTION("no applier was ever set") {
        world.history.set_material_applier(nullptr);
        CHECK_FALSE(world.undo());
    }

    CHECK(world.history.undo_count() == 0);
    CHECK(world.history.redo_count() == 0);
    CHECK(world.x(a) == 2.0F); // the earlier entry was not replayed either
    if (world.store.values.contains(world.rock)) {
        CHECK(world.roughness(world.rock) == 0.8F);
    }
}

TEST_CASE("A material assignment follows its entity through a delete and its undo",
          "[editor][history][material]") {
    MaterialWorld world;
    const Entity a = world.make("A");
    world.registry().emplace<MeshRenderer>(a, MeshRenderer{});
    world.assign(a, world.rock);
    REQUIRE(world.history.erase(world.scene, world.selection, a));

    REQUIRE(world.undo()); // the entity returns under a new handle with its component
    const Entity restored = world.selection.selected(world.registry());
    REQUIRE(restored != a);
    CHECK(world.assigned(restored) == world.rock);

    REQUIRE(world.undo()); // the assignment entry, recorded against the old handle
    CHECK_FALSE(world.registry().has<MaterialRef>(restored));
    REQUIRE(world.redo());
    CHECK(world.assigned(restored) == world.rock);
}

TEST_CASE("An assignment entry whose entity is gone logs, clears the history and changes nothing",
          "[editor][history][material]") {
    MaterialWorld world;
    const Entity a = world.make("A");
    world.registry().emplace<MeshRenderer>(a, MeshRenderer{});
    world.assign(a, world.rock);
    world.registry().destroy(a);

    CHECK_FALSE(world.undo());
    CHECK(world.history.undo_count() == 0);
}

TEST_CASE("Material entries obey the entry and byte bounds with the other entries",
          "[editor][history][material]") {
    SECTION("the entry count bound evicts the oldest first") {
        MaterialWorld world(EditHistoryLimits{.max_entries = 3, .max_bytes = 1U << 30U});
        for (int i = 1; i <= 5; ++i) {
            world.history.record_material(world.rock, with_roughness(static_cast<float>(i) / 10.0F),
                                          with_roughness(static_cast<float>(i + 1) / 10.0F));
        }
        CHECK(world.history.undo_count() == 3);
    }
    SECTION("the byte bound counts a material entry and always keeps the newest") {
        MaterialWorld probe;
        probe.history.record_material(probe.rock, with_roughness(0.1F), with_roughness(0.2F));
        const std::size_t per_entry = probe.history.undo_bytes();
        REQUIRE(per_entry > 0);

        MaterialWorld world(EditHistoryLimits{.max_entries = 100, .max_bytes = per_entry * 2});
        for (int i = 1; i <= 4; ++i) {
            world.history.record_material(world.rock, with_roughness(static_cast<float>(i) / 10.0F),
                                          with_roughness(static_cast<float>(i + 1) / 10.0F));
        }
        CHECK(world.history.undo_count() == 2);
        CHECK(world.history.undo_bytes() <= per_entry * 2);
    }
}

// ADR-0025 section 3 (0026:T002a): RigidBody and Collider are registry entries, so the snapshots
// behind delete-undo, redo and duplicate-undo/redo carry them exactly.
TEST_CASE("Delete and duplicate undo/redo keep the rigid body and collider exactly",
          "[editor][history][physics]") {
    using aurore::world::Collider;
    using aurore::world::RigidBody;
    World world;
    const Entity crate = world.make("Crate");
    const RigidBody body{.motion_type = aurore::physics::MotionType::Dynamic,
                         .mass = 2.5F,
                         .friction = 0.25F,
                         .restitution = 0.5F};
    const Collider collider{.center = {0.0F, 0.5F, 0.0F},
                            .shape = aurore::physics::BoxShape{.half_extents = {0.5F, 1.0F, 0.5F}}};
    world.registry().emplace<RigidBody>(crate, body);
    world.registry().emplace<Collider>(crate, collider);
    const auto check_physics = [&](Entity entity) {
        REQUIRE(world.registry().has<RigidBody>(entity));
        const RigidBody& actual = world.registry().get<RigidBody>(entity);
        CHECK(actual.motion_type == body.motion_type);
        CHECK(actual.mass == body.mass);
        CHECK(actual.friction == body.friction);
        CHECK(actual.restitution == body.restitution);
        REQUIRE(world.registry().has<Collider>(entity));
        CHECK(world.registry().get<Collider>(entity) == collider);
    };

    SECTION("delete, undo, redo, undo") {
        REQUIRE(world.history.erase(world.scene, world.selection, crate));
        REQUIRE(world.undo());
        const Entity restored = world.selection.selected(world.registry());
        REQUIRE(world.registry().valid(restored));
        check_physics(restored);
        REQUIRE(world.redo());
        CHECK_FALSE(world.registry().valid(restored));
        REQUIRE(world.undo());
        check_physics(world.selection.selected(world.registry()));
    }
    SECTION("duplicate, undo, redo") {
        const Entity copy = world.history.duplicate(world.scene, world.selection, crate);
        REQUIRE(copy != kNullEntity);
        check_physics(copy);
        REQUIRE(world.undo());
        CHECK_FALSE(world.registry().valid(copy));
        REQUIRE(world.redo());
        const Entity recopy = world.selection.selected(world.registry());
        REQUIRE(recopy != crate);
        check_physics(recopy);
        check_physics(crate); // the original is untouched throughout
    }
}
