#include "weather_authoring.hpp"

#include <aurore/world/fields.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "command_registry.hpp"

namespace aurore::editor {

namespace {

// Brings every number of `owner` into the range the scene loader accepts; false when one is not
// finite.
template <typename Owner> bool clamp_numbers(Owner& owner) {
    for (const world::Field<Owner>& field : world::fields_of<Owner>()) {
        for (float& number : world::field_numbers(field, owner)) {
            if (!std::isfinite(number)) {
                return false;
            }
            number = std::clamp(number, field.valid.low, field.valid.high);
        }
    }
    return true;
}

bool clamp_weather(world::Weather& weather) {
    return std::ranges::all_of(weather.states,
                               [](world::WeatherState& state) {
                                   return clamp_numbers(state.conditions.clouds) &&
                                          clamp_numbers(state.conditions.fog) &&
                                          clamp_numbers(state.conditions.wind);
                               }) &&
           std::ranges::all_of(weather.sequence,
                               [](world::WeatherStep& step) { return clamp_numbers(step); });
}

// Runs `edit` on a copy of the scene's weather and writes it, unless there is none or `edit` says
// that it changed nothing.
template <typename Edit>
bool edit_weather(scene_io::Scene& scene, EditHistory& history, const Edit& edit) {
    std::optional<world::Weather> weather = scene.weather();
    if (!weather.has_value() || !edit(*weather)) {
        return false;
    }
    set_scene_weather(scene, history, weather);
    return true;
}

} // namespace

void set_scene_weather(scene_io::Scene& scene, EditHistory& history,
                       const std::optional<world::Weather>& after) {
    std::optional<world::Weather> clamped = after;
    if (clamped.has_value() && (!world::weather_is_valid(*clamped) || !clamp_weather(*clamped))) {
        return;
    }
    if (scene.weather() == clamped) {
        return;
    }
    const std::optional<world::Weather> before = scene.weather();
    scene.set_weather(clamped);
    history.record_weather(before, clamped);
}

void enable_scene_weather(scene_io::Scene& scene, EditHistory& history, bool enabled) {
    if (!enabled) {
        set_scene_weather(scene, history, std::nullopt);
    } else if (!scene.weather().has_value()) {
        set_scene_weather(scene, history, world::ready_weather());
    }
}

bool rename_weather_state(scene_io::Scene& scene, EditHistory& history, std::size_t state,
                          std::string_view name) {
    return edit_weather(scene, history, [&](world::Weather& weather) {
        if (state >= weather.states.size() || name.empty()) {
            return false;
        }
        weather.states[state].name = name;
        return true;
    });
}

bool choose_weather_state(scene_io::Scene& scene, EditHistory& history, std::size_t state) {
    return edit_weather(scene, history, [&](world::Weather& weather) {
        if (state >= weather.states.size()) {
            return false;
        }
        weather.current = static_cast<std::uint32_t>(state);
        return true;
    });
}

bool add_weather_state(scene_io::Scene& scene, EditHistory& history) {
    return edit_weather(scene, history, [](world::Weather& weather) {
        world::WeatherState copy = weather.states[weather.current];
        copy.name += " copy";
        weather.current = static_cast<std::uint32_t>(weather.states.size());
        weather.states.push_back(std::move(copy));
        return true;
    });
}

bool remove_weather_state(scene_io::Scene& scene, EditHistory& history, std::size_t state) {
    return edit_weather(scene, history, [&](world::Weather& weather) {
        if (state >= weather.states.size() || weather.states.size() == 1) {
            return false;
        }
        weather.states.erase(weather.states.begin() + static_cast<std::ptrdiff_t>(state));
        std::erase_if(weather.sequence,
                      [&](const world::WeatherStep& step) { return step.state == state; });
        for (world::WeatherStep& step : weather.sequence) {
            step.state -= step.state > state ? 1U : 0U;
        }
        if (weather.current > state || weather.current == weather.states.size()) {
            --weather.current;
        }
        return true;
    });
}

bool add_weather_step(scene_io::Scene& scene, EditHistory& history) {
    return edit_weather(scene, history, [](world::Weather& weather) {
        const std::uint32_t state = weather.sequence.empty()
                                        ? weather.current
                                        : (weather.sequence.back().state + 1) %
                                              static_cast<std::uint32_t>(weather.states.size());
        weather.sequence.push_back({.state = state});
        return true;
    });
}

bool remove_weather_step(scene_io::Scene& scene, EditHistory& history, std::size_t step) {
    return edit_weather(scene, history, [&](world::Weather& weather) {
        if (step >= weather.sequence.size()) {
            return false;
        }
        weather.sequence.erase(weather.sequence.begin() + static_cast<std::ptrdiff_t>(step));
        return true;
    });
}

void register_weather_commands(CommandRegistry& commands, std::function<scene_io::Scene&()> scene,
                               std::function<EditHistory&()> history,
                               std::function<bool()> playing) {
    const auto disabled = [scene, playing = std::move(playing)]() -> std::optional<std::string> {
        const std::optional<world::Weather>& weather = scene().weather();
        if (!weather.has_value()) {
            return "The scene has no weather";
        }
        if (playing() && !weather->sequence.empty()) {
            return "The sequence sets the weather in Play";
        }
        return std::nullopt;
    };
    const auto choose = [scene, history](std::size_t state) {
        choose_weather_state(scene(), history(), state);
        const std::string name = scene().weather()->states[state].name;
        return CommandResult::success("Weather: " + name, {{"state", name}, {"index", state}});
    };
    commands.add(Command{
        .spec = {.name = "weather.choose",
                 .label = "Choose Weather",
                 .description = "Makes a state of the scene's weather the current one",
                 .arguments = {{.name = "state",
                                .type = ArgumentType::String,
                                .required = true,
                                .description = "The name of the state"}}},
        .disabled_reason = disabled,
        .execute = [scene, choose](const nlohmann::json& arguments) {
            const auto name = arguments.at("state").get<std::string>();
            const std::vector<world::WeatherState>& states = scene().weather()->states;
            const auto found = std::ranges::find(states, name, &world::WeatherState::name);
            if (found == states.end()) {
                return CommandResult::failed("The weather has no state named \"" + name + "\"");
            }
            return choose(static_cast<std::size_t>(found - states.begin()));
        }});
    // `forward` is how many states further the new one is, counted around the list.
    const auto add_step = [&](const char* name, const char* label, const char* description,
                              const auto& forward) {
        commands.add(Command{
            .spec = {.name = name, .label = label, .description = description, .arguments = {}},
            .disabled_reason = disabled,
            .execute = [scene, choose, forward](const nlohmann::json&) {
                const world::Weather& weather = *scene().weather();
                const std::size_t count = weather.states.size();
                return choose((weather.current + forward(count)) % count);
            }});
    };
    add_step("weather.next", "Next Weather", "Makes the next state of the weather the current one",
             [](std::size_t) { return std::size_t{1}; });
    add_step("weather.previous", "Previous Weather",
             "Makes the state before it the weather's current one",
             [](std::size_t count) { return count - 1; });
}

} // namespace aurore::editor
