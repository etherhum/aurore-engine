#include <aurore/scene_io/cloud_settings.hpp>
#include <aurore/scene_io/fog_settings.hpp>
#include <aurore/scene_io/particle_settings.hpp>
#include <aurore/scene_io/weather.hpp>
#include <aurore/scene_io/wind_settings.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <nlohmann/json.hpp>
#include <utility>

#include "json_numbers.hpp"

namespace aurore::scene_io {

namespace {

// Reads the optional member `key` of a state with the parser of the root entry of that name.
template <typename Parse, typename Settings>
std::expected<void, std::string> read_part(const nlohmann::json& state, const char* key,
                                           Parse parse, Settings& out) {
    const auto member = state.find(key);
    if (member == state.end()) {
        return {};
    }
    auto parsed = parse(*member);
    if (!parsed.settings.has_value()) {
        return std::unexpected(std::format("{}: {}", key, parsed.error));
    }
    out = *parsed.settings;
    return {};
}

std::expected<world::WeatherState, std::string> read_state(const nlohmann::json& value) {
    if (!value.is_object()) {
        return std::unexpected("not an object");
    }
    const auto name = value.find("name");
    if (name == value.end() || !name->is_string()) {
        return std::unexpected("\"name\" is missing or not a string");
    }
    world::WeatherState state{.name = name->get<std::string>(), .conditions = {}};
    world::WeatherConditions& conditions = state.conditions;
    return read_part(value, "clouds", cloud_settings_from_json, conditions.clouds)
        .and_then([&] { return read_part(value, "fog", fog_settings_from_json, conditions.fog); })
        .and_then(
            [&] { return read_part(value, "wind", wind_settings_from_json, conditions.wind); })
        .and_then([&] {
            return read_part(value, "particles", particle_settings_from_json, conditions.particles);
        })
        .transform([&] { return std::move(state); });
}

// Whether `value` is an index below `count`, stored in `out`.
bool read_index(const nlohmann::json& value, std::size_t count, std::uint32_t& out) {
    if (!value.is_number_integer() ||
        (!value.is_number_unsigned() && value.get<std::int64_t>() < 0) ||
        value.get<std::uint64_t>() >= count) {
        return false;
    }
    out = value.get<std::uint32_t>();
    return true;
}

std::expected<world::WeatherStep, std::string> read_step(const nlohmann::json& value,
                                                         std::size_t states) {
    if (!value.is_object()) {
        return std::unexpected("not an object");
    }
    world::WeatherStep step;
    if (const auto state = value.find("state");
        state == value.end() || !read_index(*state, states, step.state)) {
        return std::unexpected("\"state\" is not the index of a state");
    }
    if (!read_number(value, "hold", 0.0F, kUnbounded, false, step.hold)) {
        return std::unexpected("\"hold\" is not a finite number >= 0");
    }
    if (!read_number(value, "transition", world::kMinWeatherTransition, kUnbounded, false,
                     step.transition)) {
        return std::unexpected("\"transition\" is not a finite number >= 1");
    }
    return step;
}

WeatherParse malformed(std::string error) {
    return {.settings = std::nullopt, .error = std::move(error)};
}

} // namespace

nlohmann::json weather_to_json(const world::Weather& weather) {
    nlohmann::json states = nlohmann::json::array();
    for (const world::WeatherState& state : weather.states) {
        states.push_back({{"name", state.name},
                          {"clouds", cloud_settings_to_json(state.conditions.clouds)},
                          {"fog", fog_settings_to_json(state.conditions.fog)},
                          {"wind", wind_settings_to_json(state.conditions.wind)},
                          {"particles", particle_settings_to_json(state.conditions.particles)}});
    }
    nlohmann::json sequence = nlohmann::json::array();
    for (const world::WeatherStep& step : weather.sequence) {
        sequence.push_back(
            {{"state", step.state}, {"hold", step.hold}, {"transition", step.transition}});
    }
    return {{"states", std::move(states)},
            {"current", weather.current},
            {"sequence", std::move(sequence)}};
}

WeatherParse weather_from_json(const nlohmann::json& value) {
    if (!value.is_object()) {
        return malformed("the weather entry is not an object");
    }
    world::Weather weather;
    const auto states = value.find("states");
    if (states == value.end() || !states->is_array() || states->empty()) {
        return malformed("the weather has no list of states");
    }
    for (const nlohmann::json& entry : *states) {
        auto state = read_state(entry);
        if (!state) {
            return malformed(
                std::format("the weather state {}: {}", weather.states.size(), state.error()));
        }
        weather.states.push_back(std::move(*state));
    }
    if (const auto current = value.find("current");
        current != value.end() && !read_index(*current, weather.states.size(), weather.current)) {
        return malformed("the weather current is not the index of a state");
    }
    if (const auto sequence = value.find("sequence"); sequence != value.end()) {
        if (!sequence->is_array()) {
            return malformed("the weather sequence is not a list");
        }
        for (const nlohmann::json& entry : *sequence) {
            const auto step = read_step(entry, weather.states.size());
            if (!step) {
                return malformed(
                    std::format("the weather step {}: {}", weather.sequence.size(), step.error()));
            }
            weather.sequence.push_back(*step);
        }
    }
    return {.settings = std::move(weather), .error = {}};
}

} // namespace aurore::scene_io
