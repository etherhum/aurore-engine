// 0051:T010 (spec R6, ADR-0054 D5): what is done to several entities is one undo step, which brings
// every value back exactly.

#include <aurore/ecs/name.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/fields.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../editor/edit_history.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/group_fields.hpp"
#include "../editor/selection_state.hpp"

namespace editor = aurore::editor;
namespace world = aurore::world;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using Catch::Approx;

namespace {

// Roots A, B, C and D; B holds B1 and B2, and B1 holds B3.
struct Group {
    aurore::scene_io::Scene scene;
    editor::SelectionState selection;
    editor::EditHistory history;

    explicit Group(editor::EditHistoryLimits limits = {}) : history(limits) {
        for (const char* name : {"A", "B", "C", "D"}) {
            make(name, kNullEntity);
        }
        make("B1", find("B"));
        make("B2", find("B"));
        make("B3", find("B1"));
    }
    aurore::ecs::Registry& registry() {
        return scene.registry();
    }
    void make(const char* name, Entity parent) {
        const Entity entity = editor::create_entity(scene, parent);
        registry().emplace<aurore::ecs::Name>(entity, aurore::ecs::Name{.value = name});
        registry().get<world::Transform>(entity).position.x = 0.1F * static_cast<float>(name[0]);
    }
    std::string name(Entity entity) {
        return registry().get<aurore::ecs::Name>(entity).value;
    }
    Entity find(std::string_view wanted) {
        for (const Entity entity : editor::hierarchy_order(registry())) {
            if (name(entity) == wanted) {
                return entity;
            }
        }
        return kNullEntity;
    }
    std::span<const Entity> select(std::initializer_list<const char*> names) {
        std::vector<Entity> entities;
        for (const char* const wanted : names) {
            entities.push_back(find(wanted));
        }
        selection.select_all(registry(), std::move(entities));
        return selection.all(registry());
    }
    std::string selected() {
        std::string names;
        for (const Entity entity : selection.all(registry())) {
            names += name(entity) + " ";
        }
        return names;
    }
    std::string below(const std::vector<Entity>& entities) {
        std::string text;
        for (const Entity entity : entities) {
            text += (text.empty() ? "" : " ") + name(entity);
            if (registry().has<world::Children>(entity)) {
                const std::vector<Entity> children =
                    registry().get<world::Children>(entity).children;
                text += children.empty() ? "" : "(" + below(children) + ")";
            }
        }
        return text;
    }
    // The roots by name: the scene keeps no order of them.
    std::string tree() {
        std::vector<Entity> roots = editor::root_entities(registry());
        std::ranges::sort(roots, {}, [this](Entity entity) { return name(entity); });
        return below(roots);
    }
    float& x(std::string_view wanted) {
        return registry().get<world::Transform>(find(wanted)).position.x;
    }
};

constexpr const char* kTree = "A B(B1(B3) B2) C D";

template <typename Owner> const world::Field<Owner>& field(std::string_view name) {
    for (const world::Field<Owner>& each : world::fields_of<Owner>()) {
        if (each.name == name) {
            return each;
        }
    }
    FAIL("no field " << name);
    return world::fields_of<Owner>().front();
}

} // namespace

TEST_CASE("the top ones of a group leave out what is below another", "[editor][group]") {
    Group group;
    std::string names;
    for (const Entity entity :
         editor::top_level(group.registry(), group.select({"B3", "C", "B2", "B", "A"}))) {
        names += group.name(entity);
    }
    CHECK(names == "CBA");
    CHECK(editor::top_level(group.registry(), {}).empty());
}

TEST_CASE("a group is deleted in one step", "[editor][group]") {
    Group group;
    REQUIRE(group.history.erase(group.scene, group.selection, group.select({"A", "B1", "B", "D"})));
    CHECK(group.tree() == "B2 B3 C");
    CHECK(group.selected().empty());
    CHECK(group.history.undo_count() == 1);

    const float x = 0.1F * static_cast<float>('B');
    for (int round = 0; round < 2; ++round) {
        REQUIRE(group.history.undo(group.scene, group.selection));
        CHECK(group.tree() == kTree);
        CHECK(group.selected() == "D B1 B A ");
        CHECK(group.x("B1") == x);
        CHECK(group.history.undo_count() == 0);
        CHECK(group.history.redo_count() == 1);
        REQUIRE(group.history.redo(group.scene, group.selection));
        CHECK(group.tree() == "B2 B3 C");
        CHECK(group.selected().empty());
    }
    CHECK_FALSE(group.history.erase(group.scene, group.selection, std::span<const Entity>{}));
    CHECK(group.history.undo_count() == 1);
}

TEST_CASE("the undo of a deleted group keeps the order of the Hierarchy", "[editor][group]") {
    Group group;
    group.selection.select_all(group.registry(), editor::hierarchy_order(group.registry()));
    REQUIRE(
        group.history.erase(group.scene, group.selection, group.selection.all(group.registry())));
    CHECK(editor::root_entities(group.registry()).empty());
    REQUIRE(group.history.undo(group.scene, group.selection));
    CHECK(group.below(editor::root_entities(group.registry())) == kTree);
}

TEST_CASE("a group is duplicated in one step and its copies are selected", "[editor][group]") {
    Group group;
    const Entity copy =
        group.history.duplicate(group.scene, group.selection, group.select({"B", "B3", "C", "A"}));
    CHECK(group.name(copy) == "A (Copy)");
    CHECK(group.selected() == "B (Copy) C (Copy) A (Copy) ");
    const std::string after = group.tree();
    CHECK(after == "A A (Copy) B(B1(B3) B2) B (Copy)(B1(B3) B2) C C (Copy) D");
    CHECK(group.history.undo_count() == 1);

    REQUIRE(group.history.undo(group.scene, group.selection));
    CHECK(group.tree() == kTree);
    CHECK(group.selected().empty());
    REQUIRE(group.history.redo(group.scene, group.selection));
    CHECK(group.tree() == after);
    CHECK(group.selection.all(group.registry()).size() == 3);
}

TEST_CASE("a group is reparented in one step, or not at all", "[editor][group]") {
    Group group;
    const std::vector<Entity> below_itself = {group.find("A"), group.find("B")};
    CHECK_FALSE(group.history.reparent(group.scene, below_itself, group.find("B3")));
    CHECK(group.tree() == kTree);
    CHECK(group.history.undo_count() == 0);

    REQUIRE(
        group.history.reparent(group.scene, group.select({"D", "B3", "B1", "A"}), group.find("C")));
    CHECK(group.tree() == "B(B2) C(A B1(B3) D)");
    CHECK(group.history.undo_count() == 1);
    REQUIRE(group.history.undo(group.scene, group.selection));
    CHECK(group.tree() == kTree);
    CHECK(group.selected() == "D B3 B1 A "); // as it was, with its main entity
    REQUIRE(group.history.redo(group.scene, group.selection));
    CHECK(group.tree() == "B(B2) C(A B1(B3) D)");
}

TEST_CASE("an interaction with a group is one step that restores exact values", "[editor][group]") {
    Group group;
    const std::span<const Entity> all = group.select({"A", "C", "D"});
    const std::vector<Entity> moved(all.begin(), all.end());
    const float a = group.x("A");
    const float d = group.x("D");

    group.history.begin_edit<world::Transform>(group.registry(), moved);
    group.history.end_edit<world::Transform>(group.registry());
    CHECK(group.history.undo_count() == 0); // nothing changed

    group.history.begin_edit<world::Transform>(group.registry(), moved);
    group.x("A") = 7.0F;
    group.x("D") = std::nextafter(d, 10000.0F); // too little for an edit of its own
    group.history.end_edit<world::Transform>(group.registry());
    CHECK(group.history.undo_count() == 1);

    group.selection.clear();
    REQUIRE(group.history.undo(group.scene, group.selection));
    CHECK(group.x("A") == a);
    CHECK(group.x("D") == d);
    CHECK(group.selected() == "A D "); // those that it changed
    REQUIRE(group.history.redo(group.scene, group.selection));
    CHECK(group.x("A") == 7.0F);
}

TEST_CASE("the bounds of the history count and drop whole steps", "[editor][group]") {
    Group group({.max_entries = 2});
    for (const char* const each : {"A", "C", "D"}) {
        const Entity entity = group.find(each);
        const std::vector<Entity> pair = {entity, group.find("B")};
        group.history.begin_edit<world::Transform>(group.registry(), pair);
        group.x(each) = 1.0F;
        group.x("B") += 1.0F;
        group.history.end_edit<world::Transform>(group.registry());
    }
    CHECK(group.history.undo_count() == 2);
    REQUIRE(group.history.undo(group.scene, group.selection));
    REQUIRE(group.history.undo(group.scene, group.selection));
    CHECK_FALSE(group.history.undo(group.scene, group.selection));
    CHECK(group.x("A") == 1.0F); // the first step is gone as a whole
    CHECK(group.x("B") == Approx((0.1F * static_cast<float>('B')) + 1.0F));
}

TEST_CASE("a step of which one entry cannot be replayed changes nothing", "[editor][group]") {
    Group group;
    const std::vector<Entity> pair = {group.find("A"), group.find("D")};
    group.history.begin_edit<world::Transform>(group.registry(), pair);
    group.x("A") = 1.0F;
    group.x("D") = 2.0F;
    group.history.end_edit<world::Transform>(group.registry());
    group.registry().destroy(group.find("A")); // behind the history's back; D is replayed first
    CHECK_FALSE(group.history.undo(group.scene, group.selection));
    CHECK(group.registry().get<world::Transform>(pair[1]).position.x == 2.0F);
    CHECK_FALSE(group.history.can_undo());
}

TEST_CASE("an edit of a field gives the others the changed number only", "[editor][group]") {
    const world::Field<world::Transform>& position = field<world::Transform>("position");
    const world::Transform shown{.position = {1.0F, 2.0F, 3.0F}};
    world::Transform other{.position = {1.0F, 5.0F, 6.0F}, .scale = {2.0F, 2.0F, 2.0F}};
    CHECK(editor::field_differences(position, shown, other) == 0b110U);
    editor::share_field(position, {.changed = 0b010U}, shown, other);
    CHECK(other.position == aurore::core::Vec3(1.0F, 2.0F, 6.0F));
    CHECK(other.scale == aurore::core::Vec3(2.0F));

    // The same for one angle of a rotation.
    const world::Field<world::Transform>& rotation = field<world::Transform>("rotation");
    other.rotation = glm::quat(glm::radians(aurore::core::Vec3{10.0F, 20.0F, 30.0F}));
    CHECK(editor::field_differences(rotation, shown, other) == 0b111U);
    editor::share_field(rotation, {.changed = 0b100U, .degrees = {0.0F, 0.0F, 45.0F}}, shown,
                        other);
    const aurore::core::Vec3 degrees = editor::degrees_of(other.rotation);
    CHECK(degrees.x == Approx(10.0F));
    CHECK(degrees.y == Approx(20.0F));
    CHECK(degrees.z == Approx(45.0F));

    // An entity without the field: a directional light has no range.
    world::Light sun{.type = world::LightType::Directional};
    CHECK_FALSE(editor::has_field(field<world::Light>("range"), sun));
    CHECK_FALSE(editor::has_field(field<world::Light>("fog_strength"), sun));

    // The inner angle of one spot, shared with a narrower one, widens that one's cone.
    world::Light wide = world::default_light(world::LightType::Spot);
    wide.outer_angle_degrees = 90.0F;
    wide.inner_angle_degrees = 60.0F;
    world::Light narrow = world::default_light(world::LightType::Spot);
    editor::share_field(field<world::Light>("inner_angle_degrees"), {.changed = 1U}, wide, narrow);
    CHECK(narrow.inner_angle_degrees == 60.0F);
    CHECK(narrow.outer_angle_degrees == 60.0F);
}
