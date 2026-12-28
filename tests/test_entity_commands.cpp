#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/scene_io/component_serialization.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>

#include <catch2/catch_test_macros.hpp>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>

#include "../editor/command_registry.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/entity_commands.hpp"
#include "../editor/selection_state.hpp"

namespace {

namespace ecs = aurore::ecs;
namespace world = aurore::world;
using aurore::core::AssetId;
using aurore::editor::CommandRegistry;
using aurore::editor::CommandResult;
using aurore::editor::EditHistory;
using aurore::editor::SelectionState;
using aurore::scene_io::Scene;
using nlohmann::json;

constexpr ecs::EntityGuid kGuid{0xfedcba9876543210ULL};
constexpr const char* kGuidText = "fedcba9876543210";

struct World {
    Scene scene;
    EditHistory history;
    SelectionState selection;
    ecs::Entity entity = scene.registry().create(kGuid);

    World() {
        auto& registry = scene.registry();
        registry.emplace<world::Transform>(entity);
        registry.emplace<ecs::Name>(entity, ecs::Name{.value = "Lamp"});
        registry.emplace<world::Light>(entity, world::default_light(world::LightType::Point));
    }

    json serialized() {
        json result = json::object();
        for (const auto& entry : aurore::scene_io::component_registry()) {
            if (entry.has(scene.registry(), entity)) {
                result[entry.name] = entry.save(scene.registry(), entity);
            }
        }
        return result;
    }
};

struct Commands {
    World world;
    World* active = &world;
    CommandRegistry registry;

    Commands() {
        aurore::editor::register_entity_commands(
            registry, [this]() -> Scene& { return active->scene; },
            [this]() -> EditHistory& { return active->history; });
    }

    CommandResult get() const {
        return registry.run("entity.get", {{"guid", kGuidText}});
    }

    CommandResult set(const std::string& component, const json& value) const {
        return registry.run("entity.set",
                            {{"guid", kGuidText}, {"component", component}, {"value", value}});
    }
};

} // namespace

TEST_CASE("entity.get reads the current scene and entity.set uses its own history",
          "[editor][commands][entity]") {
    Commands commands;
    World other;
    other.scene.registry().get<ecs::Name>(other.entity).value = "Sun";
    commands.active = &other;
    const auto result = commands.get();
    REQUIRE(result.ok());
    CHECK(result.data.at("guid") == kGuidText);
    CHECK(result.data.at("components") == other.serialized());
    CHECK(other.history.pushes() == 0);
    REQUIRE(commands.set("Name", "Moon").ok());
    CHECK(other.scene.registry().get<ecs::Name>(other.entity).value == "Moon");
    CHECK(other.history.undo_count() == 1);
    CHECK(commands.world.history.pushes() == 0);
    commands.active = &commands.world;
    CHECK(commands.get().data.at("components").at("Name") == "Lamp");
}

TEST_CASE("entity.set changes one serialized component in a single undoable step",
          "[editor][commands][entity]") {
    Commands commands;
    auto& world = commands.world;
    auto& registry = world.scene.registry();
    registry.emplace<world::MeshRenderer>(world.entity,
                                          world::MeshRenderer{.mesh = AssetId::generate()});
    registry.emplace<world::MaterialRef>(world.entity,
                                         world::MaterialRef{.material = AssetId::generate()});
    registry.emplace<world::RigidBody>(world.entity);
    registry.emplace<world::Collider>(world.entity);
    registry.emplace<world::Camera>(world.entity);
    registry.emplace<world::CharacterController>(world.entity);
    registry.emplace<world::Animator>(world.entity, world::Animator{.idle = "Idle_Loop"});

    const json before = world.serialized();
    REQUIRE(commands.get().data.at("components") == before);
    const json edits = {
        {"Light", {{"color", {0.25, 0.5, 1.0}}}},
        {"Name", "Blue lamp"},
        {"Transform", {{"position", {-1.0, 0.0, 9.0}}}},
        {"MeshRenderer", {{"mesh", AssetId::generate().to_string()}, {"first_index", 12}}},
        {"MaterialRef", {{"material", AssetId::generate().to_string()}}},
        {"RigidBody", {{"mass", 4.0}}},
        {"Collider", {{"center", {1.0, 2.0, 3.0}}}},
        {"CharacterController", {{"walk_speed", 2.0}, {"run_speed", 6.5}, {"acceleration", 12.0}}},
        {"Animator", {{"walk", "Walk_Loop"}, {"run", "no such clip"}}},
        {"Camera", {{"fov_degrees", 75.0}}},
    };
    for (const auto& [name, value] : edits.items()) {
        CAPTURE(name, value.dump());
        json after = before;
        if (value.is_object()) {
            after.at(name).update(value);
        } else {
            after.at(name) = value;
        }
        const auto result = commands.set(name, value);
        INFO(result.message);
        REQUIRE(result.ok());
        CHECK(world.serialized() == after);
        CHECK(world.history.undo_count() == 1);
        CHECK(world.history.redo_count() == 0);
        REQUIRE(world.history.undo(world.scene, world.selection));
        CHECK(world.serialized() == before);
        REQUIRE(world.history.redo(world.scene, world.selection));
        CHECK(world.serialized() == after);
        REQUIRE(world.history.undo(world.scene, world.selection));
    }
}

TEST_CASE("A Transform edit below the gizmo tolerance remains undoable",
          "[editor][commands][entity]") {
    Commands commands;
    auto& world = commands.world;
    const auto before = world.serialized();
    auto transform = commands.get().data.at("components").at("Transform");
    constexpr float delta = 1.0e-6F;
    transform.at("position").at(0) = delta;
    REQUIRE(commands.set("Transform", transform).ok());
    CHECK(world.scene.registry().get<world::Transform>(world.entity).position.x == delta);
    REQUIRE(world.history.undo(world.scene, world.selection));
    CHECK(world.serialized() == before);
}

TEST_CASE("A brush stroke disables writes while a no-op preserves redo",
          "[editor][commands][entity]") {
    World world;
    CommandRegistry registry;
    bool stroke = true;
    aurore::editor::register_entity_commands(
        registry, [&]() -> Scene& { return world.scene; },
        [&]() -> EditHistory& { return world.history; }, {}, [&] { return stroke; });
    const auto set = [&](const char* value) {
        return registry.run("entity.set",
                            {{"guid", kGuidText}, {"component", "Name"}, {"value", value}});
    };
    CHECK(registry.disabled_reason("entity.set").has_value());
    CHECK(registry.run("entity.get", {{"guid", kGuidText}}).ok());
    CHECK_FALSE(set("Other").ok());
    CHECK(world.history.pushes() == 0);
    stroke = false;
    REQUIRE(set("Other").ok());
    REQUIRE(world.history.undo(world.scene, world.selection));
    const auto unchanged = set("Lamp");
    REQUIRE(unchanged.ok());
    CHECK(unchanged.data.at("changed") == false);
    CHECK(world.history.can_redo());
}

TEST_CASE("entity.set separates a light colour edit from an open Inspector interaction",
          "[editor][commands][entity]") {
    Commands commands;
    auto& world = commands.world;
    auto& registry = world.scene.registry();
    const auto original = world.serialized();
    world.history.begin_edit<aurore::world::Light>(registry, world.entity);
    registry.get<world::Light>(world.entity).intensity = 128.0F;
    const auto scrubbed = world.serialized();
    REQUIRE(commands.set("Light", {{"color", {0.5, 0.75, 0.25}}}).ok());
    CHECK(world.history.undo_count() == 2);
    REQUIRE(world.history.undo(world.scene, world.selection));
    CHECK(world.serialized() == scrubbed);
    REQUIRE(world.history.undo(world.scene, world.selection));
    CHECK(world.serialized() == original);
}

TEST_CASE("Invalid entity arguments leave component values and the redo branch intact",
          "[editor][commands][entity]") {
    Commands commands;
    auto& world = commands.world;
    world.scene.registry().emplace<world::MeshRenderer>(
        world.entity, world::MeshRenderer{.mesh = AssetId::generate()});
    const auto before = world.serialized();
    REQUIRE(commands.set("Name", "Redo target").ok());
    REQUIRE(world.history.undo(world.scene, world.selection));
    for (const char* guid : {"", "0", "0000000000000000", "fedcba987654321g", "fedcba98765432100",
                             "0000000000000001", "FEDCBA9876543210"}) {
        CAPTURE(guid);
        CHECK_FALSE(commands.registry.run("entity.get", {{"guid", guid}}).ok());
        CHECK_FALSE(
            commands.registry
                .run("entity.set", {{"guid", guid}, {"component", "Name"}, {"value", "Wrong"}})
                .ok());
    }
    CHECK_FALSE(commands.registry.run("entity.get", {{"guid", kGuid.value}}).ok());
    CHECK_FALSE(
        commands.registry.run("entity.set", {{"guid", kGuidText}, {"component", "Name"}}).ok());
    const auto reject = [&](const std::string& name, const json& value) {
        CAPTURE(name, value.dump());
        const auto result = commands.set(name, value);
        CHECK_FALSE(result.ok());
        CHECK_FALSE(result.message.empty());
        CHECK(world.serialized() == before);
        CHECK(world.history.pushes() == 1);
        CHECK(world.history.undo_count() == 0);
        CHECK(world.history.redo_count() == 1);
    };
    reject("Unknown", json::object());
    reject("light", {{"intensity", 12}});
    reject("Camera", {{"distance", 4}});
    reject("EntityGuid", "0000000000000002");
    reject("Name", 123);
    reject("Name", "");
    reject("Name", std::string(64, 'x'));
    reject("Light", nullptr);
    reject("Light", json::object());
    reject("Light", {{"colour", {0.1, 0.2, 0.3}}, {"intensity", 100}});
    reject("Light", {{"color", {1, -1, 1}}, {"intensity", 100}});
    reject("Light", {{"range", 0}});
    reject("Transform", {{"position", {1, 2}}});
    reject("Transform", {{"rotation", {1, 0, 0}}});
    reject("Transform", {{"scale", {1, 1}}});
    reject("Transform", {{"rotation", {0, 0, 0, 0}}});
    reject("Transform", {{"position", {true, 2, 3}}});
    reject("Transform", {{"scale", {1, 2, 3, 4}}});
    reject("Transform", {{"position", {1, 2, std::numeric_limits<double>::infinity()}}});
    reject("MeshRenderer", {{"mesh", "invalid"}});
    reject("MeshRenderer", {{"first_index", -1}});
    reject("MeshRenderer", {{"first_index", 1.5}});
    reject("MeshRenderer", {{"first_index", 4294967296ULL}});
    REQUIRE(world.history.redo(world.scene, world.selection));
    CHECK(world.scene.registry().get<ecs::Name>(world.entity).value == "Redo target");
}
