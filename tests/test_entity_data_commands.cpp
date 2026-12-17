#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/terrain.hpp>

#include <catch2/catch_test_macros.hpp>

#include "../editor/command_registry.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/entity_commands.hpp"
#include "../editor/selection_state.hpp"

TEST_CASE("Terrain and vegetation accept their text JSON and reject damaged binary values",
          "[editor][commands][entity]") {
    using namespace aurore;
    using nlohmann::json;
    scene_io::Scene world;
    auto& registry = world.registry();
    const auto entity = registry.create(ecs::EntityGuid{1});
    registry.emplace<world::Transform>(entity);
    world::Terrain settings;
    settings.sample_count = world::kMinTerrainSampleCount;
    registry.emplace<world::Terrain>(entity, procedural::make_generated_terrain(settings));
    registry.emplace<world::Vegetation>(entity);
    editor::EditHistory history;
    editor::SelectionState selection;
    editor::CommandRegistry commands;
    bool playing = false;
    editor::register_entity_commands(
        commands, [&]() -> scene_io::Scene& { return world; },
        [&]() -> editor::EditHistory& { return history; }, [&] { return playing; });
    const std::string guid = "0000000000000001";
    const auto get = [&] {
        return json::parse(commands.run("entity.get", {{"guid", guid}}).data.dump())
            .at("components");
    };
    const json before = get();
    for (const std::string name : {"Terrain", "Vegetation"}) {
        CAPTURE(name);
        auto value = before.at(name);
        const auto set = [&] {
            return commands.run("entity.set",
                                {{"guid", guid}, {"component", name}, {"value", value}});
        };
        const auto pushes = history.pushes();
        REQUIRE(set().ok());
        CHECK(history.pushes() == pushes);
        if (name == "Terrain") {
            value.at("spacing") = 2.0;
        } else {
            value.at("grass").at("enabled") = false;
        }
        playing = true;
        CHECK(set().status == editor::CommandStatus::Refused);
        playing = false;
        CHECK(get() == before);
        REQUIRE(set().ok());
        CHECK(get().at(name) == value);
        REQUIRE(history.undo_count() == 1);
        REQUIRE(history.undo(world, selection));
        CHECK(get() == before);
        auto& bytes = value.at(name == "Terrain" ? "heights" : "instances").at("bytes");
        bytes.at(0) = 256;
        CHECK_FALSE(set().ok());
        CHECK(get() == before);
        CHECK(history.can_redo());
    }
}
