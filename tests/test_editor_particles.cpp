// 0053:T001 (ADR-0056 Decision 7): the editor's authoring of the scene's particles and its command,
// without a window.
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/particle_settings.hpp>
#include <aurore/world/weather.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <limits>

#include "../editor/command_registry.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/environment_state.hpp"
#include "../editor/particle_authoring.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/weather_authoring.hpp"

using namespace aurore;
using world::ParticleSettings;

namespace {

struct Fixture {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
};

} // namespace

TEST_CASE("particles are brought into the valid ranges, a drag is one step, a bad one is refused",
          "[editor][particles]") {
    Fixture f;
    editor::set_scene_particles(f.scene, f.history, {}); // as they are
    CHECK(f.history.undo_count() == 0);

    f.history.begin_environment_edit(f.scene.registry());
    for (const float dust : {0.2F, 0.6F, 3.0F}) {
        editor::set_scene_particles(f.scene, f.history, {.dust = dust});
    }
    f.history.end_environment_edit();
    CHECK(f.scene.particles() == ParticleSettings{.dust = 1.0F});
    CHECK(f.history.undo_count() == 1);

    editor::set_scene_particles(f.scene, f.history,
                                {.rain = std::numeric_limits<float>::quiet_NaN()});
    CHECK(f.scene.particles() == ParticleSettings{.dust = 1.0F});
    REQUIRE(f.history.undo(f.scene, f.selection));
    CHECK(f.scene.particles() == ParticleSettings{});
    REQUIRE(f.history.redo(f.scene, f.selection));
    CHECK(f.scene.particles() == ParticleSettings{.dust = 1.0F});
}

TEST_CASE("the particles command sets the scene's own, or those of the current weather",
          "[editor][particles][weather]") {
    Fixture f;
    bool playing = false;
    editor::CommandRegistry commands;
    editor::register_particle_commands(
        commands, [&]() -> scene_io::Scene& { return f.scene; },
        [&]() -> editor::EditHistory& { return f.history; }, [&] { return playing; });

    CHECK(commands.run("particles.set", {{"dust", 0.5}, {"leaves", 0.25}}).ok());
    // The others keep their values.
    const auto result = commands.run("particles.set", {{"leaf_color_first", {1.0, 0.5, 0.0}}});
    REQUIRE(result.ok());
    CHECK(result.data.at("dust") == 0.5);
    const ParticleSettings own{
        .dust = 0.5F, .leaves = 0.25F, .leaf_color_first = {1.0F, 0.5F, 0.0F}};
    CHECK(f.scene.particles() == own);
    CHECK(f.history.undo_count() == 2);

    CHECK(commands.run("particles.set", {{"rain", 1.5}}).status == editor::CommandStatus::Failed);
    CHECK(commands.run("particles.set", {{"leaf_color_second", {1.0}}}).status ==
          editor::CommandStatus::Failed);
    CHECK(commands.run("particles.set", {{"hail", 1.0}}).status ==
          editor::CommandStatus::InvalidArguments);
    CHECK(f.scene.particles() == own);

    editor::enable_scene_weather(f.scene, f.history, true);
    CHECK(commands.run("particles.set", {{"pollen", 0.75}}).ok());
    ParticleSettings current = world::ready_weather().states[1].conditions.particles;
    current.pollen = 0.75F;
    CHECK(f.scene.weather()->states[1].conditions.particles == current);
    CHECK(f.scene.particles() == own);
    REQUIRE(f.history.undo(f.scene, f.selection));
    CHECK(f.scene.weather() == world::ready_weather());

    playing = true;
    CHECK(commands.run("particles.set", {{"pollen", 0.5}}).ok());
    REQUIRE(editor::add_weather_step(f.scene, f.history));
    CHECK(commands.run("particles.set", {{"pollen", 0.1}}).status ==
          editor::CommandStatus::Refused);
}

TEST_CASE("the renderer gets the scene's particles, or its weather's, with the wind",
          "[editor][particles]") {
    scene_io::Scene scene;
    scene.set_particles({.dust = 0.5F,
                         .pollen = 0.25F,
                         .leaves = 0.75F,
                         .rain = 1.0F,
                         .leaf_color_first = {0.1F, 0.2F, 0.3F},
                         .leaf_color_second = {0.4F, 0.5F, 0.6F}});
    scene.set_wind({.velocity = {1.0F, 2.0F, 3.0F}, .gustiness = 0.75F});
    const auto own = editor::particle_input_for(editor::scene_air(scene));
    CHECK(own.dust == 0.5F);
    CHECK(own.pollen == 0.25F);
    CHECK(own.leaves == 0.75F);
    CHECK(own.leaf_color_first == core::Vec3{0.1F, 0.2F, 0.3F});
    CHECK(own.leaf_color_second == core::Vec3{0.4F, 0.5F, 0.6F});
    CHECK(own.wind_velocity == core::Vec3{1.0F, 2.0F, 3.0F});
    CHECK(own.wind_gustiness == 0.75F);

    world::Weather weather = world::ready_weather();
    weather.states[weather.current].conditions.particles = {.dust = 0.125F};
    weather.states[weather.current].conditions.wind.velocity = {7.0F, 0.0F, 0.0F};
    scene.set_weather(weather);
    const auto now = editor::particle_input_for(editor::scene_air(scene));
    CHECK(now.dust == 0.125F);
    CHECK(now.pollen == 0.0F);
    CHECK(now.wind_velocity.x == 7.0F);
}
