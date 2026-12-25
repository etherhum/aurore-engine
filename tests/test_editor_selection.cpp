#include <aurore/core/asset_id.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <vector>

#include "../editor/selection_state.hpp"

using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Registry;
using aurore::editor::EditHistory;
using aurore::editor::load_scene_preserving_selection;
using aurore::editor::replace_with_empty_scene;
using aurore::editor::SelectionState;
using aurore::scene_io::Scene;
using aurore::world::Transform;

namespace {
struct ScopedSceneFile {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("aurore_editor_selection_" + aurore::core::AssetId::generate().to_string() + ".json");

    ScopedSceneFile() = default;
    ~ScopedSceneFile() {
        std::filesystem::remove(path);
    }
    ScopedSceneFile(const ScopedSceneFile&) = delete;
    ScopedSceneFile& operator=(const ScopedSceneFile&) = delete;
    ScopedSceneFile(ScopedSceneFile&&) = delete;
    ScopedSceneFile& operator=(ScopedSceneFile&&) = delete;
};

Entity add_transform(Scene& scene, float x) {
    const Entity entity = scene.registry().create();
    scene.registry().emplace<Transform>(entity, Transform{.position = {x, 0.0F, 0.0F}});
    return entity;
}
} // namespace

TEST_CASE("Shared selection accepts live zero and nonrendered entities, and explicit deselection",
          "[editor][selection]") {
    Registry registry;
    const Entity first = registry.create();
    const Entity second = registry.create();
    REQUIRE((first == Entity{0, 0}));
    SelectionState selection;

    selection.select(registry, first);
    CHECK(selection.selected(registry) == first);
    selection.select(registry, second);
    CHECK(selection.selected(registry) == second);
    selection.select(registry, kNullEntity);
    CHECK(selection.selected(registry) == kNullEntity);
    CHECK(registry.valid(first));
    CHECK(registry.valid(second));
}

TEST_CASE("Deleted selection clears before consumption and cannot alias a recycled entity",
          "[editor][selection]") {
    Registry registry;
    const Entity selected = registry.create();
    const Entity other = registry.create();
    SelectionState selection;
    selection.select(registry, selected);
    const auto older_intent = selection.begin_intent();

    registry.destroy(selected);
    const Entity recycled = registry.create();
    REQUIRE(recycled.index == selected.index);
    REQUIRE(recycled.generation != selected.generation);
    CHECK(selection.selected(registry) == kNullEntity);
    CHECK_FALSE(selection.apply_result(registry, older_intent, other));
    CHECK(selection.selected(registry) == kNullEntity);

    selection.select(registry, recycled);
    CHECK(selection.selected(registry) == recycled);
}

TEST_CASE("Invalid explicit selection leaves a valid selection and intent unchanged",
          "[editor][selection]") {
    Registry registry;
    const Entity current = registry.create();
    const Entity stale = registry.create();
    registry.destroy(stale);
    SelectionState selection;
    selection.select(registry, current);
    const auto intent = selection.begin_intent();

    selection.select(registry, stale);
    CHECK(selection.selected(registry) == current);
    CHECK(selection.apply_result(registry, intent, current));
}

TEST_CASE("Unavailable and invalid results preserve selection rather than becoming background",
          "[editor][selection]") {
    Registry registry;
    const Entity current = registry.create();
    const Entity stale = registry.create();
    SelectionState selection;
    selection.select(registry, current);
    const auto intent = selection.begin_intent();

    SECTION("unavailable read") {
        CHECK_FALSE(selection.apply_result(registry, intent, std::nullopt));
    }
    SECTION("recycled target with the original generation") {
        registry.destroy(stale);
        const Entity recycled = registry.create();
        REQUIRE(recycled.index == stale.index);
        REQUIRE(registry.valid(recycled));
        CHECK_FALSE(selection.apply_result(registry, intent, stale));
    }
    SECTION("invalid index is not the null sentinel") {
        CHECK_FALSE(selection.apply_result(registry, intent, Entity{0xFFFFFFFFU, 1}));
    }
    CHECK(selection.selected(registry) == current);
}

TEST_CASE("A genuine background result clears selection and consumes its intent",
          "[editor][selection]") {
    Registry registry;
    const Entity entity = registry.create();
    SelectionState selection;
    selection.select(registry, entity);
    const auto intent = selection.begin_intent();

    REQUIRE(selection.apply_result(registry, intent, kNullEntity));
    CHECK(selection.selected(registry) == kNullEntity);
    CHECK_FALSE(selection.apply_result(registry, intent, entity));
    CHECK(selection.selected(registry) == kNullEntity);
}

TEST_CASE("Hierarchy reselection supersedes an older background result even for the same entity",
          "[editor][selection]") {
    Registry registry;
    const Entity entity = registry.create();
    SelectionState selection;
    selection.select(registry, entity);
    const auto older_intent = selection.begin_intent();

    selection.select(registry, entity);
    CHECK_FALSE(selection.apply_result(registry, older_intent, kNullEntity));
    CHECK(selection.selected(registry) == entity);
}

TEST_CASE("Explicit clear supersedes an older hit and the latest admitted intent wins",
          "[editor][selection]") {
    Registry registry;
    const Entity first = registry.create();
    const Entity second = registry.create();
    SelectionState selection;
    selection.select(registry, first);
    const auto older_intent = selection.begin_intent();

    SECTION("explicit deselect") {
        selection.clear();
        CHECK_FALSE(selection.apply_result(registry, older_intent, second));
        CHECK(selection.selected(registry) == kNullEntity);
    }
    SECTION("newer query") {
        const auto latest_intent = selection.begin_intent();
        CHECK_FALSE(selection.apply_result(registry, older_intent, second));
        CHECK(selection.selected(registry) == first);
        REQUIRE(selection.apply_result(registry, latest_intent, second));
        CHECK(selection.selected(registry) == second);
    }
}

TEST_CASE("Scene replacement rejects another scene's equal handle independently of intent revision",
          "[editor][selection]") {
    Scene original;
    Scene replacement;
    const Entity first = original.registry().create();
    const Entity equal_handle = replacement.registry().create();
    REQUIRE(first == equal_handle);
    SelectionState selection;
    selection.select(original.registry(), first);
    const auto original_epoch = selection.scene_epoch();
    const auto older_intent = selection.begin_intent();

    selection.scene_replaced();
    CHECK(selection.selected(replacement.registry()) == kNullEntity);
    CHECK_FALSE(selection.apply_result(replacement.registry(), older_intent, equal_handle));
    auto wrong_scene_intent = selection.begin_intent();
    wrong_scene_intent.scene_epoch = original_epoch;
    CHECK_FALSE(selection.apply_result(replacement.registry(), wrong_scene_intent, equal_handle));
    CHECK(selection.selected(replacement.registry()) == kNullEntity);

    const auto current_intent = selection.begin_intent();
    REQUIRE(selection.apply_result(replacement.registry(), current_intent, equal_handle));
    CHECK(selection.selected(replacement.registry()) == equal_handle);
}

TEST_CASE("Several entities are selected in order and the last one is the main one",
          "[editor][selection]") {
    Registry registry;
    const Entity a = registry.create();
    const Entity b = registry.create();
    const Entity c = registry.create();
    SelectionState selection;
    const auto all = [&] {
        const auto entities = selection.all(registry);
        return std::vector<Entity>(entities.begin(), entities.end());
    };

    selection.toggle(registry, a);
    selection.toggle(registry, b);
    selection.toggle(registry, c);
    CHECK(all() == std::vector{a, b, c});
    CHECK(selection.selected(registry) == c);

    selection.focus(registry, a); // in it: the others stay
    CHECK(all() == std::vector{b, c, a});
    selection.toggle(registry, a);
    CHECK(all() == std::vector{b, c});
    CHECK(selection.selected(registry) == c);
    CHECK_FALSE(selection.contains(a));

    SECTION("a destroyed entity leaves, and its slot's next one does not come in") {
        const auto older = selection.begin_intent();
        registry.destroy(c);
        const Entity recycled = registry.create();
        REQUIRE(recycled.index == c.index);
        CHECK(all() == std::vector{b});
        CHECK(selection.selected(registry) == b);
        CHECK_FALSE(selection.contains(recycled));
        CHECK_FALSE(selection.apply_result(registry, older, a, true));
        CHECK(all() == std::vector{b});
    }
    SECTION("an invalid handle changes nothing") {
        registry.destroy(a);
        selection.toggle(registry, a);
        selection.toggle(registry, kNullEntity);
        selection.focus(registry, a);
        CHECK(all() == std::vector{b, c});
    }
    SECTION("an entity outside of it takes its place") {
        selection.focus(registry, a);
        CHECK(all() == std::vector{a});
    }
    SECTION("a list loses its doubles and invalid handles and keeps its last one") {
        const Entity gone = registry.create();
        registry.destroy(gone);
        selection.select_all(registry, {a, b, gone, c, kNullEntity, a});
        CHECK(all() == std::vector{b, c, a});
        selection.select_all(registry, {});
        CHECK(selection.selected(registry) == kNullEntity);
    }
}

TEST_CASE("A range goes from the anchor to the row, which becomes the main one",
          "[editor][selection]") {
    Registry registry;
    std::vector<Entity> rows(6);
    for (Entity& row : rows) {
        row = registry.create();
    }
    SelectionState selection;
    const auto all = [&] {
        const auto entities = selection.all(registry);
        return std::vector<Entity>(entities.begin(), entities.end());
    };

    selection.select(registry, rows[2]);
    selection.select_range(registry, rows, rows[4], false);
    CHECK(all() == std::vector{rows[2], rows[3], rows[4]});
    // The next one starts at the same row, also upwards.
    selection.select_range(registry, rows, rows[0], false);
    CHECK(all() == std::vector{rows[2], rows[1], rows[0]});

    SECTION("added to the selection") {
        selection.toggle(registry, rows[4]);
        selection.select_range(registry, rows, rows[5], true);
        CHECK(all() == std::vector{rows[2], rows[1], rows[0], rows[4], rows[5]});
    }
    SECTION("the anchor is in a closed row or gone: the main one takes its place") {
        const std::vector<Entity> visible{rows[0], rows[1], rows[3]};
        selection.select_range(registry, visible, rows[3], false);
        CHECK(all() == std::vector{rows[0], rows[1], rows[3]});
    }
    SECTION("without either it is the row alone") {
        selection.clear();
        selection.select_range(registry, rows, rows[3], false);
        CHECK(all() == std::vector{rows[3]});
    }
    SECTION("a row that is not visible changes nothing") {
        selection.select_range(registry, std::vector{rows[0], rows[1]}, rows[5], false);
        CHECK(all() == std::vector{rows[2], rows[1], rows[0]});
    }
}

TEST_CASE("Committed scene load clears selection and invalidates old requests with equal handles",
          "[editor][selection][scene]") {
    ScopedSceneFile file;
    Scene saved;
    const Entity saved_entity = add_transform(saved, 17.0F);
    REQUIRE(saved.save(file.path));
    auto current = std::make_unique<Scene>();
    const Entity original = add_transform(*current, -3.0F);
    REQUIRE(original == saved_entity);
    SelectionState selection;
    selection.select(current->registry(), original);
    const auto intent = selection.begin_intent();
    EditHistory history;
    history.record_transform(original, Transform{}, Transform{.position = {1.0F, 0.0F, 0.0F}});
    REQUIRE(history.can_undo());

    const auto loaded = load_scene_preserving_selection(
        current, selection, history, file.path, [&](Scene& candidate) {
            REQUIRE(candidate.registry().get<Transform>(saved_entity).position.x == 17.0F);
            candidate.registry().get<Transform>(saved_entity).scale = {2.0F, 3.0F, 4.0F};
        });
    REQUIRE(loaded);
    CHECK(current->registry().get<Transform>(saved_entity).position.x == 17.0F);
    CHECK(current->registry().get<Transform>(saved_entity).scale.x == 2.0F);
    CHECK(selection.selected(current->registry()) == kNullEntity);
    CHECK_FALSE(selection.apply_result(current->registry(), intent, saved_entity));
    // The entry named an entity of the replaced scene; a numerically equal handle in the new
    // scene is a different entity, so the history is gone.
    CHECK_FALSE(history.can_undo());
}

TEST_CASE("New Scene commits an empty scene like a load", "[editor][selection][scene]") {
    auto current = std::make_unique<Scene>();
    const Entity original = add_transform(*current, -3.0F);
    SelectionState selection;
    selection.select(current->registry(), original);
    const auto intent = selection.begin_intent();
    EditHistory history;
    history.record_transform(original, Transform{}, Transform{.position = {1.0F, 0.0F, 0.0F}});
    REQUIRE(history.can_undo());
    const Scene* replaced = current.get();

    replace_with_empty_scene(current, selection, history);
    REQUIRE(current != nullptr);
    CHECK(current.get() != replaced);
    CHECK_FALSE(current->registry().valid(original));
    CHECK(selection.selected(current->registry()) == kNullEntity);
    CHECK_FALSE(selection.apply_result(current->registry(), intent, original));
    CHECK_FALSE(history.can_undo());
    CHECK_FALSE(history.can_redo());
}

TEST_CASE("Failed real scene load preserves the active scene, selection and request eligibility",
          "[editor][selection][scene]") {
    ScopedSceneFile file;
    {
        std::ofstream output(file.path);
        output << R"({"version":999,"entities":[]})";
    }
    auto current = std::make_unique<Scene>();
    const Entity entity = add_transform(*current, 23.0F);
    SelectionState selection;
    selection.select(current->registry(), entity);
    const auto intent = selection.begin_intent();
    EditHistory history;
    history.record_transform(entity, Transform{}, Transform{.position = {1.0F, 0.0F, 0.0F}});

    const auto loaded = load_scene_preserving_selection(
        current, selection, history, file.path, [](Scene&) { FAIL("Invalid file was prepared"); });
    CHECK_FALSE(loaded);
    CHECK(current->registry().get<Transform>(entity).position.x == 23.0F);
    CHECK(selection.selected(current->registry()) == entity);
    CHECK(selection.apply_result(current->registry(), intent, entity));
    CHECK(history.undo_count() == 1);
}

TEST_CASE("Failed loaded-scene preparation cannot commit or clear the existing selection",
          "[editor][selection][scene]") {
    ScopedSceneFile file;
    Scene saved;
    add_transform(saved, 11.0F);
    REQUIRE(saved.save(file.path));
    auto current = std::make_unique<Scene>();
    const Entity entity = add_transform(*current, -9.0F);
    SelectionState selection;
    selection.select(current->registry(), entity);
    const auto intent = selection.begin_intent();
    EditHistory history;
    history.record_transform(entity, Transform{}, Transform{.position = {1.0F, 0.0F, 0.0F}});

    CHECK_THROWS_AS(static_cast<void>(load_scene_preserving_selection(
                        current, selection, history, file.path,
                        [](Scene&) { throw std::runtime_error("Candidate preparation failed"); })),
                    std::runtime_error);
    CHECK(current->registry().get<Transform>(entity).position.x == -9.0F);
    CHECK(selection.selected(current->registry()) == entity);
    CHECK(selection.apply_result(current->registry(), intent, entity));
    CHECK(history.undo_count() == 1);
}
