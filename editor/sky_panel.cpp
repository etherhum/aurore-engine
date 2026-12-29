#include "sky_panel.hpp"

#include <aurore/world/weather.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>

#include "cloud_authoring.hpp"
#include "fog_authoring.hpp"
#include "inspector_fields.hpp"
#include "kit/widgets.hpp"
#include "particle_authoring.hpp"
#include "sky_authoring.hpp"
#include "time_authoring.hpp"
#include "weather_authoring.hpp"

namespace aurore::editor {

namespace {

// Whether the weather takes the place of what a section edits, which it then says.
bool replaced_by_weather(const scene_io::Scene& scene) {
    if (scene.weather().has_value()) {
        kit::hint("The weather above sets it.");
    }
    return scene.weather().has_value();
}

// The described fields of a part of the scene's weather, which `part` finds in it.
template <typename Value, typename Part>
void draw_weather_fields(scene_io::Scene& scene, EditHistory& history, const Part& part) {
    draw_setting_fields<Value>(
        scene, history,
        [&] {
            world::Weather weather = *scene.weather();
            return part(weather);
        },
        [&](scene_io::Scene& target, EditHistory& edits, const Value& value) {
            world::Weather weather = *target.weather();
            part(weather) = value;
            set_scene_weather(target, edits, weather);
        });
}

// A list of the weather's states; returns the one that was chosen.
std::optional<std::size_t> choose_state(const world::Weather& weather, std::size_t current) {
    std::optional<std::size_t> chosen;
    if (const kit::Scope list = kit::combo("State", weather.states[current].name)) {
        for (std::size_t i = 0; i < weather.states.size(); ++i) {
            const kit::Scope id = kit::ids(static_cast<int>(i)); // two may share a name
            if (kit::option(weather.states[i].name, i == current) && i != current) {
                chosen = i;
            }
        }
    }
    return chosen;
}

void draw_state_name(scene_io::Scene& scene, EditHistory& history, std::size_t state) {
    constexpr std::size_t kNameRoom = 128;
    const std::string& name = scene.weather()->states[state].name;
    // While it is held, the widget keeps its own text.
    std::array<char, kNameRoom> buffer{};
    std::ranges::copy(name.substr(0, kNameRoom - 1), buffer.begin());
    const bool edited = kit::text_field("Name", buffer);
    const WidgetEdit edit = last_widget_edit("Name", edited);
    if (edit.begins) {
        history.begin_environment_edit(scene.registry());
    }
    if (edited) {
        rename_weather_state(scene, history, state, buffer.data());
    }
    if (edit.ends) {
        history.end_environment_edit();
    }
}

void draw_weather_sequence(scene_io::Scene& scene, EditHistory& history) {
    std::optional<std::size_t> removed;
    for (std::size_t i = 0; i < scene.weather()->sequence.size(); ++i) {
        const kit::Scope id = kit::ids(static_cast<int>(i));
        world::Weather weather = *scene.weather();
        if (const auto state = choose_state(weather, weather.sequence[i].state)) {
            weather.sequence[i].state = static_cast<std::uint32_t>(*state);
            set_scene_weather(scene, history, weather);
        }
        draw_weather_fields<world::WeatherStep>(
            scene, history,
            [i](world::Weather& all) -> world::WeatherStep& { return all.sequence[i]; });
        if (kit::button("Remove Step")) {
            removed = i;
        }
    }
    if (removed.has_value()) {
        remove_weather_step(scene, history, *removed);
    }
    if (kit::button("Add Step")) {
        add_weather_step(scene, history);
    }
    kit::hint(scene.weather()->sequence.empty()
                  ? "Without steps the current state stays in Play."
                  : "Play goes through these states, then starts again.");
}

} // namespace

void draw_sky_section(scene_io::Scene& scene, EditHistory& history) {
    if (!kit::section("Sky and exposure")) {
        return;
    }
    const kit::Scope id = kit::ids("sky");
    draw_setting_fields<world::ExposureSettings>(
        scene, history, [&] { return scene.exposure(); }, &set_scene_exposure);

    bool sky_on = scene.sky().has_value();
    if (kit::checkbox("Computed sky", sky_on)) {
        enable_scene_sky(scene, history, sky_on);
    }
    kit::tooltip("Draws the sky from the sun and the atmosphere and lights the scene "
                 "with it, in place of the environment image.");
    if (scene.sky().has_value()) {
        draw_setting_fields<world::SkySettings>(
            scene, history, [&] { return *scene.sky(); }, &set_scene_sky);
        kit::hint(scene.time_of_day().has_value()
                      ? "The time of day below moves the sun."
                      : "The sun is the first directional light: rotate it to move the "
                        "sun.");
        if (scene.environment().has_value()) {
            kit::hint("The computed sky replaces the environment above.");
        }
    }
}

void draw_time_section(scene_io::Scene& scene, EditHistory& history, const ClockStatus& status) {
    if (!kit::section("Time of day")) {
        return;
    }
    const kit::Scope id = kit::ids("time");
    bool on = scene.time_of_day().has_value();
    if (kit::checkbox("Sun follows the hour", on)) {
        enable_scene_time_of_day(scene, history, on);
    }
    kit::tooltip("Moves the first directional light, the sun, across the sky.");
    if (!scene.time_of_day().has_value()) {
        return;
    }
    draw_setting_fields<world::TimeOfDay>(
        scene, history, [&] { return *scene.time_of_day(); }, &set_scene_time_of_day);
    kit::hint(status.play_hour.has_value()
                  ? "It is " + hour_text(*status.play_hour) + " in Play, which started at " +
                        hour_text(scene.time_of_day()->hour) + "."
                  : "It is " + hour_text(scene.time_of_day()->hour) + ".");
    if (!status.has_sun) {
        kit::hint("The scene has no directional light to be the sun.");
    } else if (!scene.sky().has_value()) {
        kit::hint("Turn on the computed sky to see the sky change too.");
    }
}

void draw_fog_section(scene_io::Scene& scene, EditHistory& history) {
    if (!kit::section("Volumetric fog")) {
        return;
    }
    const kit::Scope id = kit::ids("fog");
    if (replaced_by_weather(scene)) {
        return;
    }
    bool fog_on = scene.fog().has_value();
    if (kit::checkbox("Volumetric fog", fog_on)) {
        enable_scene_fog(scene, history, fog_on);
    }
    kit::tooltip("A height fog lit by the sun, its shadows, the sky and the point "
                 "lights, volumetric near the camera.");
    if (scene.fog().has_value()) {
        draw_setting_fields<world::FogSettings>(
            scene, history, [&] { return *scene.fog(); }, &set_scene_fog);
        kit::hint("The fog drifts with the wind below.");
    }
}

void draw_clouds_section(scene_io::Scene& scene, EditHistory& history) {
    if (!kit::section("Clouds")) {
        return;
    }
    const kit::Scope id = kit::ids("clouds");
    if (replaced_by_weather(scene)) {
        return;
    }
    bool clouds_on = scene.clouds().has_value();
    if (kit::checkbox("Volumetric clouds", clouds_on)) {
        enable_scene_clouds(scene, history, clouds_on);
    }
    kit::tooltip("Two layers of clouds lit by the sun and the computed sky.");
    if (scene.clouds().has_value()) {
        if (!scene.sky().has_value()) {
            kit::hint("The clouds need the computed sky: turn it on above.");
        }
        draw_setting_fields<world::CloudSettings>(
            scene, history, [&] { return *scene.clouds(); }, &set_scene_clouds);
        kit::hint("The clouds drift with the wind below.");
    }
}

void draw_particles_section(scene_io::Scene& scene, EditHistory& history) {
    if (!kit::section("Particles")) {
        return;
    }
    const kit::Scope id = kit::ids("particles");
    if (replaced_by_weather(scene)) {
        return;
    }
    draw_setting_fields<world::ParticleSettings>(
        scene, history, [&] { return scene.particles(); }, &set_scene_particles);
    kit::hint("The particles drift with the wind below.");
}

void draw_weather_section(scene_io::Scene& scene, EditHistory& history) {
    if (!kit::section("Weather")) {
        return;
    }
    const kit::Scope id = kit::ids("weather");
    bool weather_on = scene.weather().has_value();
    if (kit::checkbox("Weather", weather_on)) {
        enable_scene_weather(scene, history, weather_on);
    }
    kit::tooltip("States that set the clouds, the fog, the wind and the particles together, in "
                 "place of the scene's own.");
    if (!scene.weather().has_value()) {
        return;
    }
    if (!scene.sky().has_value()) {
        kit::hint("The clouds need the computed sky: turn it on above.");
    }
    if (const auto state = choose_state(*scene.weather(), scene.weather()->current)) {
        choose_weather_state(scene, history, *state);
    }
    const std::size_t current = scene.weather()->current;
    {
        const kit::Scope state = kit::ids(static_cast<int>(current));
        draw_state_name(scene, history, current);
        const auto conditions = [current](world::Weather& weather) -> world::WeatherConditions& {
            return weather.states[current].conditions;
        };
        if (const kit::Scope open = kit::tree("Clouds")) {
            draw_weather_fields<world::CloudSettings>(
                scene, history, [&](world::Weather& weather) -> world::CloudSettings& {
                    return conditions(weather).clouds;
                });
        }
        if (const kit::Scope open = kit::tree("Fog")) {
            draw_weather_fields<world::FogSettings>(
                scene, history, [&](world::Weather& weather) -> world::FogSettings& {
                    return conditions(weather).fog;
                });
        }
        if (const kit::Scope open = kit::tree("Wind")) {
            draw_weather_fields<world::WindSettings>(
                scene, history, [&](world::Weather& weather) -> world::WindSettings& {
                    return conditions(weather).wind;
                });
        }
        if (const kit::Scope open = kit::tree("Particles")) {
            draw_weather_fields<world::ParticleSettings>(
                scene, history, [&](world::Weather& weather) -> world::ParticleSettings& {
                    return conditions(weather).particles;
                });
        }
    }
    if (kit::button("Add State", {.tooltip = "Adds a copy of this state."})) {
        add_weather_state(scene, history);
    }
    kit::same_line();
    if (kit::button("Remove State", {.enabled = scene.weather()->states.size() > 1})) {
        remove_weather_state(scene, history, scene.weather()->current);
    }
    if (const kit::Scope open = kit::tree("Sequence")) {
        draw_weather_sequence(scene, history);
    }
}

void draw_wind_section(scene_io::Scene& scene, EditHistory& history) {
    if (!kit::section("Wind")) {
        return;
    }
    const kit::Scope id = kit::ids("wind");
    if (replaced_by_weather(scene)) {
        return;
    }
    draw_setting_fields<world::WindSettings>(
        scene, history, [&] { return scene.wind(); }, &set_scene_wind);
    kit::hint("The plants and the grass bend in this wind; the fog and the clouds drift with it.");
}

} // namespace aurore::editor
