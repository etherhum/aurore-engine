#include <aurore/ecs/name.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>

#include "../editor/edit_history.hpp"
#include "../editor/entity_name.hpp"
#include "../editor/selection_state.hpp"

using aurore::ecs::Entity;
using aurore::ecs::Name;
using aurore::ecs::Registry;
using namespace aurore::editor;

TEST_CASE("entity_label shows the Name or the Entity <index> fallback", "[editor][name]") {
    Registry registry;
    const Entity first = registry.create();
    const Entity second = registry.create();
    registry.emplace<Name>(second, Name{.value = "Lamp"});

    CHECK(entity_label(registry, first) == "Entity 0");
    CHECK(entity_label(registry, second) == "Lamp");
    CHECK(unnamed_entity_label(second) == "Entity 1");
}

TEST_CASE("entity_label ignores an empty stored name and a destroyed entity's old name",
          "[editor][name]") {
    Registry registry;
    const Entity entity = registry.create();
    registry.emplace<Name>(entity, Name{.value = ""});
    CHECK(entity_label(registry, entity) == "Entity 0");

    registry.get<Name>(entity).value = "Old";
    registry.destroy(entity);
    const Entity reused = registry.create(); // same index, new generation
    REQUIRE(reused.index == entity.index);
    // The stale handle never reads the replacement's data and the replacement
    // does not inherit the destroyed entity's name.
    CHECK(entity_label(registry, entity) == "Entity 0");
    CHECK(entity_label(registry, reused) == "Entity 0");
}

TEST_CASE("set_entity_name stores the normalized name and reports changes", "[editor][name]") {
    Registry registry;
    const Entity entity = registry.create();

    CHECK(set_entity_name(registry, entity, "  Crate  "));
    REQUIRE(registry.has<Name>(entity));
    CHECK(registry.get<Name>(entity).value == "Crate");

    CHECK_FALSE(set_entity_name(registry, entity, "Crate"));     // unchanged
    CHECK_FALSE(set_entity_name(registry, entity, " Crate\t ")); // unchanged after normalization
    CHECK(set_entity_name(registry, entity, "Barrel"));
    CHECK(registry.get<Name>(entity).value == "Barrel");
}

TEST_CASE("set_entity_name with empty or whitespace-only text removes the name", "[editor][name]") {
    Registry registry;
    const Entity entity = registry.create();
    CHECK_FALSE(set_entity_name(registry, entity, "   ")); // nothing to remove
    CHECK_FALSE(registry.has<Name>(entity));

    REQUIRE(set_entity_name(registry, entity, "Crate"));
    CHECK(set_entity_name(registry, entity, " \t "));
    CHECK_FALSE(registry.has<Name>(entity));
    CHECK(entity_label(registry, entity) == "Entity 0");

    // An invalid (ill-formed UTF-8) edit is "unnamed", i.e. removal, never a stored value.
    REQUIRE(set_entity_name(registry, entity, "Crate"));
    CHECK(set_entity_name(registry, entity, "\xFF"));
    CHECK_FALSE(registry.has<Name>(entity));
}

TEST_CASE("set_entity_name truncates over-long input and allows duplicate names",
          "[editor][name]") {
    Registry registry;
    const Entity first = registry.create();
    const Entity second = registry.create();

    REQUIRE(set_entity_name(registry, first, std::string(100, 'x')));
    CHECK(registry.get<Name>(first).value == std::string(aurore::ecs::kMaxNameBytes, 'x'));

    REQUIRE(set_entity_name(registry, first, "Same"));
    REQUIRE(set_entity_name(registry, second, "Same"));
    CHECK(registry.get<Name>(first).value == registry.get<Name>(second).value);
    CHECK(first != second);
}

TEST_CASE("set_entity_name ignores a stale entity handle", "[editor][name]") {
    Registry registry;
    const Entity entity = registry.create();
    registry.destroy(entity);
    const Entity replacement = registry.create();

    CHECK_FALSE(set_entity_name(registry, entity, "Ghost"));
    CHECK_FALSE(registry.has<Name>(replacement));
}

namespace {
void type_into(NameEditSession& session, std::string_view text) {
    REQUIRE(text.size() < session.capacity());
    std::copy(text.begin(), text.end(), session.buffer());
    session.buffer()[text.size()] = '\0';
}
} // namespace

TEST_CASE("NameEditSession loads the current name while idle", "[editor][name]") {
    Registry registry;
    const Entity named = registry.create();
    const Entity unnamed = registry.create();
    registry.emplace<Name>(named, Name{.value = "Crate"});

    NameEditSession session;
    EditHistory history;
    session.sync_idle_buffer(registry, named, 1);
    CHECK(std::string(session.buffer()) == "Crate");
    session.sync_idle_buffer(registry, unnamed, 1);
    CHECK(std::string(session.buffer()).empty());
    CHECK_FALSE(session.editing());
}

TEST_CASE("NameEditSession keeps typed text while editing and commits once when the field "
          "goes inactive",
          "[editor][name]") {
    Registry registry;
    const Entity entity = registry.create();

    NameEditSession session;
    EditHistory history;
    session.sync_idle_buffer(registry, entity, 1);
    session.mark_editing();
    type_into(session, "  Lamp  ");
    session.sync_idle_buffer(registry, entity, 1); // a frame while editing must not reload
    CHECK(std::string(session.buffer()) == "  Lamp  ");

    session.settle(registry, history, true); // still active: nothing committed
    CHECK_FALSE(registry.has<Name>(entity));
    CHECK(session.editing());

    session.settle(registry, history, false); // Enter / focus loss
    CHECK(registry.get<Name>(entity).value == "Lamp");
    CHECK_FALSE(session.editing());
    session.settle(registry, history, false); // never committed twice
    CHECK(registry.get<Name>(entity).value == "Lamp");
    CHECK(history.undo_count() == 1);
}

TEST_CASE("NameEditSession reverted or unchanged text leaves the name as it was",
          "[editor][name]") {
    Registry registry;
    const Entity entity = registry.create();
    registry.emplace<Name>(entity, Name{.value = "Crate"});

    NameEditSession session;
    EditHistory history;
    session.sync_idle_buffer(registry, entity, 1);
    session.mark_editing(); // activated, then Escape restored the original text
    session.settle(registry, history, false);
    CHECK(registry.get<Name>(entity).value == "Crate");
    CHECK(history.undo_count() == 0); // nothing changed, nothing to undo
}

TEST_CASE("NameEditSession commits an abandoned edit to the entity it was typed for",
          "[editor][name]") {
    Registry registry;
    const Entity first = registry.create();
    const Entity second = registry.create();
    registry.emplace<Name>(second, Name{.value = "Keep"});

    NameEditSession session;
    EditHistory history;
    session.sync_idle_buffer(registry, first, 1);
    session.mark_editing();
    type_into(session, "Typed");

    session.reconcile(registry, history, second, 1); // selection moved to another entity
    CHECK(registry.get<Name>(first).value == "Typed");
    CHECK(registry.get<Name>(second).value == "Keep");
    CHECK_FALSE(session.editing());
    CHECK(history.undo_count() == 1);

    // The new entity's field starts from its own name, not the abandoned text.
    session.sync_idle_buffer(registry, second, 1);
    CHECK(std::string(session.buffer()) == "Keep");
}

TEST_CASE("NameEditSession ignores an abandoned edit whose entity was deleted", "[editor][name]") {
    Registry registry;
    const Entity doomed = registry.create();

    NameEditSession session;
    EditHistory history;
    session.sync_idle_buffer(registry, doomed, 1);
    session.mark_editing();
    type_into(session, "Ghost");
    registry.destroy(doomed);
    const Entity replacement = registry.create(); // same slot, new generation

    session.reconcile(registry, history, aurore::ecs::kNullEntity, 1);
    CHECK_FALSE(registry.has<Name>(replacement));
    CHECK_FALSE(session.editing());
    CHECK(history.undo_count() == 0);
}

TEST_CASE("NameEditSession discards an edit across a scene replacement, even for an equal handle",
          "[editor][name]") {
    Registry old_scene;
    const Entity old_entity = old_scene.create();

    NameEditSession session;
    EditHistory history;
    session.sync_idle_buffer(old_scene, old_entity, 1);
    session.mark_editing();
    type_into(session, "Stale");

    Registry new_scene; // a fresh Scene restarts handles: numerically equal entity
    const Entity new_entity = new_scene.create();
    REQUIRE(new_entity == old_entity);

    session.reconcile(new_scene, history, aurore::ecs::kNullEntity, 2); // swap cleared selection
    CHECK_FALSE(new_scene.has<Name>(new_entity));
    CHECK_FALSE(session.editing());
    CHECK(history.undo_count() == 0);

    // Even if the new scene's entity is selected, nothing is retargeted.
    session.sync_idle_buffer(new_scene, new_entity, 2);
    session.settle(new_scene, history, false);
    CHECK_FALSE(new_scene.has<Name>(new_entity));
}

TEST_CASE("NameEditSession never overflows its buffer for an over-long stored name",
          "[editor][name]") {
    Registry registry;
    const Entity entity = registry.create();
    // A writer that bypassed normalize_name.
    registry.emplace<Name>(entity, Name{.value = std::string(500, 'x')});

    NameEditSession session;
    EditHistory history;
    session.sync_idle_buffer(registry, entity, 1);
    CHECK(std::string(session.buffer()).size() == session.capacity() - 1);
    CHECK(session.buffer()[session.capacity() - 1] == '\0');
}

TEST_CASE("A committed name edit is one undo entry that restores the previous text or unnamed",
          "[editor][name][history]") {
    aurore::scene_io::Scene scene;
    SelectionState selection;
    EditHistory history;
    const Entity entity = scene.registry().create();
    NameEditSession session;

    // unnamed -> "Lamp"
    session.sync_idle_buffer(scene.registry(), entity, 1);
    session.mark_editing();
    type_into(session, "  Lamp  ");
    session.settle(scene.registry(), history, false);
    // "Lamp" -> "Torch"
    session.sync_idle_buffer(scene.registry(), entity, 1);
    session.mark_editing();
    type_into(session, "Torch");
    session.settle(scene.registry(), history, false);
    REQUIRE(history.undo_count() == 2);

    REQUIRE(history.undo(scene, selection));
    CHECK(scene.registry().get<Name>(entity).value == "Lamp"); // the normalized text, not "  Lamp "
    REQUIRE(history.undo(scene, selection));
    CHECK_FALSE(scene.registry().has<Name>(entity));
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.registry().get<Name>(entity).value == "Lamp");

    SECTION("clearing the field records the removal") {
        REQUIRE(history.redo(scene, selection));
        session.sync_idle_buffer(scene.registry(), entity, 1);
        session.mark_editing();
        type_into(session, "   ");
        session.settle(scene.registry(), history, false);
        CHECK_FALSE(scene.registry().has<Name>(entity));
        REQUIRE(history.undo(scene, selection));
        CHECK(scene.registry().get<Name>(entity).value == "Torch");
    }
}
