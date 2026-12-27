// 0052:T009 (ADR-0055 Decision 7): the editor's authoring of the scene's weather, its commands and
// what a frame takes from it, without a window.
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/weather.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <limits>
#include <optional>

#include "../editor/cloud_authoring.hpp"
#include "../editor/command_registry.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/environment_state.hpp"
#include "../editor/fog_authoring.hpp"
#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/weather_authoring.hpp"

using namespace aurore;
using world::Weather;

namespace {

struct Fixture {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;

    [[nodiscard]] const Weather& weather() const {
        return *scene.weather();
    }
};

} // namespace

TEST_CASE("turning the weather on gives the ready states, and off keeps the scene's own air",
          "[editor][weather]") {
    Fixture f;
    editor::enable_scene_clouds(f.scene, f.history, true);
    const std::size_t steps = f.history.undo_count();
    editor::enable_scene_weather(f.scene, f.history, true);
    CHECK(f.scene.weather() == world::ready_weather());
    editor::enable_scene_weather(f.scene, f.history, true); // already on
    CHECK(f.history.undo_count() == steps + 1);
    editor::enable_scene_weather(f.scene, f.history, false);
    CHECK_FALSE(f.scene.weather().has_value());
    CHECK(f.scene.clouds() == world::CloudSettings{});
    REQUIRE(f.history.undo(f.scene, f.selection));
    CHECK(f.scene.weather() == world::ready_weather());
    REQUIRE(f.history.undo(f.scene, f.selection));
    CHECK_FALSE(f.scene.weather().has_value());
}

TEST_CASE("the states are renamed, chosen, added and removed, one undo step each",
          "[editor][weather]") {
    Fixture f;
    CHECK_FALSE(editor::add_weather_state(f.scene, f.history)); // no weather
    editor::enable_scene_weather(f.scene, f.history, true);
    const std::size_t steps = f.history.undo_count();

    CHECK(editor::rename_weather_state(f.scene, f.history, 1, "Morning"));
    CHECK(f.weather().states[1].name == "Morning");
    CHECK_FALSE(editor::rename_weather_state(f.scene, f.history, 1, ""));
    CHECK_FALSE(editor::rename_weather_state(f.scene, f.history, 6, "None"));
    CHECK(editor::choose_weather_state(f.scene, f.history, 4));
    CHECK_FALSE(editor::choose_weather_state(f.scene, f.history, 6));
    CHECK(f.weather().current == 4);

    CHECK(editor::add_weather_state(f.scene, f.history));
    REQUIRE(f.weather().states.size() == 7);
    CHECK(f.weather().current == 6);
    CHECK(f.weather().states[6].name == "Stormy copy");
    CHECK(f.weather().states[6].conditions == f.weather().states[4].conditions);
    CHECK(f.history.undo_count() == steps + 3);

    // The steps of a removed state go with it, and the others keep naming theirs.
    Weather weather = f.weather();
    weather.sequence = {{.state = 0}, {.state = 2}, {.state = 6}};
    editor::set_scene_weather(f.scene, f.history, weather);
    CHECK(editor::remove_weather_state(f.scene, f.history, 2));
    REQUIRE(f.weather().sequence.size() == 2);
    CHECK(f.weather().sequence[0].state == 0);
    CHECK(f.weather().sequence[1].state == 5);
    CHECK(f.weather().states[5].name == "Stormy copy");
    CHECK(f.weather().current == 5);
    CHECK(editor::remove_weather_state(f.scene, f.history, 5)); // the last one, and current
    CHECK(f.weather().current == 4);
    REQUIRE(f.history.undo(f.scene, f.selection));
    REQUIRE(f.history.undo(f.scene, f.selection));
    CHECK(f.scene.weather() == weather);

    while (f.weather().states.size() > 1) {
        REQUIRE(editor::remove_weather_state(f.scene, f.history, 0));
        REQUIRE(world::weather_is_valid(f.weather()));
    }
    CHECK_FALSE(editor::remove_weather_state(f.scene, f.history, 0));
}

TEST_CASE("the sequence gets a step in the next state, and loses one", "[editor][weather]") {
    Fixture f;
    editor::enable_scene_weather(f.scene, f.history, true);
    REQUIRE(editor::choose_weather_state(f.scene, f.history, 4));
    for (int i = 0; i < 3; ++i) {
        CHECK(editor::add_weather_step(f.scene, f.history));
    }
    REQUIRE(f.weather().sequence.size() == 3);
    CHECK(f.weather().sequence[0].state == 4);
    CHECK(f.weather().sequence[1].state == 5);
    CHECK(f.weather().sequence[2].state == 0);
    CHECK(editor::remove_weather_step(f.scene, f.history, 1));
    CHECK_FALSE(editor::remove_weather_step(f.scene, f.history, 2));
    CHECK(f.weather().sequence[1].state == 0);
}

TEST_CASE("a weather is brought into the valid ranges, a drag is one step, a bad one is refused",
          "[editor][weather]") {
    Fixture f;
    editor::enable_scene_weather(f.scene, f.history, true);
    const std::size_t steps = f.history.undo_count();
    Weather weather = f.weather();
    f.history.begin_environment_edit(f.scene.registry());
    for (const float coverage : {0.5F, 0.8F, 3.0F}) {
        weather.states[0].conditions.clouds.low_coverage = coverage;
        editor::set_scene_weather(f.scene, f.history, weather);
    }
    f.history.end_environment_edit();
    CHECK(f.weather().states[0].conditions.clouds.low_coverage == 1.0F);
    CHECK(f.history.undo_count() == steps + 1);

    weather = f.weather();
    weather.sequence = {{.state = 0, .hold = -1.0F, .transition = 0.0F}};
    editor::set_scene_weather(f.scene, f.history, weather);
    CHECK(f.weather().sequence[0].hold == 0.0F);
    CHECK(f.weather().sequence[0].transition == world::kMinWeatherTransition);

    const Weather kept = f.weather();
    weather.states[0].conditions.fog.density = std::numeric_limits<float>::quiet_NaN();
    editor::set_scene_weather(f.scene, f.history, weather);
    weather = kept;
    weather.current = 9;
    editor::set_scene_weather(f.scene, f.history, weather);
    CHECK(f.scene.weather() == kept);
}

TEST_CASE("a frame has the scene's own air, or its weather's at the time of Play",
          "[editor][weather]") {
    Fixture f;
    editor::enable_scene_fog(f.scene, f.history, true);
    editor::set_scene_wind(f.scene, f.history, {.velocity = {0.0F, 0.0F, 9.0F}});
    editor::SceneAir air = editor::scene_air(f.scene, 5.0);
    CHECK(air.fog == f.scene.fog());
    CHECK_FALSE(air.clouds.has_value());
    CHECK(air.wind == f.scene.wind());

    Weather weather = world::ready_weather();
    weather.states[0].conditions.clouds.thin_coverage = 0.0F;
    weather.current = 0;
    weather.sequence = {{.state = 0, .hold = 10.0F, .transition = 10.0F},
                        {.state = 3, .hold = 10.0F, .transition = 10.0F}};
    editor::set_scene_weather(f.scene, f.history, weather);
    // Nothing of what a clear sky lacks.
    air = editor::scene_air(f.scene);
    CHECK_FALSE(air.clouds.has_value());
    CHECK_FALSE(air.fog.has_value());
    CHECK(air.wind == weather.states[0].conditions.wind);

    // Play's copy follows the sequence, and gives the same at the same time.
    const editor::RuntimeCopy copy = editor::copy_scene_for_play(f.scene);
    air = editor::scene_air(*copy.scene, 25.0);
    CHECK(air.clouds == weather.states[3].conditions.clouds);
    CHECK(air.fog == weather.states[3].conditions.fog);
    air = editor::scene_air(*copy.scene, 15.0);
    CHECK(air.clouds == world::weather_at(weather, 15.0).clouds);
    CHECK(air.clouds->low_coverage > 0.0F);
    CHECK(air.clouds->low_coverage < weather.states[3].conditions.clouds.low_coverage);
    CHECK(editor::scene_air(*copy.scene, 15.0).clouds == air.clouds);
}

TEST_CASE("the weather commands choose a state, except where a sequence sets it",
          "[editor][weather]") {
    Fixture f;
    bool playing = false;
    editor::CommandRegistry commands;
    editor::register_weather_commands(
        commands, [&]() -> scene_io::Scene& { return f.scene; },
        [&]() -> editor::EditHistory& { return f.history; }, [&] { return playing; });
    CHECK(commands.run("weather.next").status == editor::CommandStatus::Refused);

    editor::enable_scene_weather(f.scene, f.history, true);
    CHECK(commands.run("weather.choose", {{"state", "Overcast"}}).ok());
    CHECK(f.weather().current == 3);
    CHECK(commands.run("weather.choose", {{"state", "Hail"}}).status ==
          editor::CommandStatus::Failed);
    CHECK(commands.run("weather.choose", {{"state", "Stormy"}}).ok());
    CHECK(commands.run("weather.next").ok());
    CHECK(commands.run("weather.next").data.at("state") == "Clear");
    CHECK(f.weather().current == 0);
    CHECK(commands.run("weather.previous").ok());
    CHECK(f.weather().current == 5);
    REQUIRE(f.history.undo(f.scene, f.selection));
    CHECK(f.weather().current == 0);

    playing = true;
    CHECK(commands.run("weather.next").ok());
    REQUIRE(editor::add_weather_step(f.scene, f.history));
    CHECK(commands.run("weather.next").status == editor::CommandStatus::Refused);
    playing = false;
    CHECK(commands.run("weather.next").ok());
}
