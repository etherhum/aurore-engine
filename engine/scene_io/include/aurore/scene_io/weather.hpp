#pragma once

#include <aurore/world/weather.hpp>

#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace aurore::scene_io {

// The scene file's `weather` object: {"states": [{"name", "clouds", "fog", "wind"}], "current",
// "sequence": [{"state", "hold", "transition"}]}. The three parts of a state are written as the
// root entries of the same names; "current" and "state" are indices of "states".
[[nodiscard]] nlohmann::json weather_to_json(const world::Weather& weather);

struct WeatherParse {
    std::optional<world::Weather> settings; // empty when the value is malformed
    std::string error;                      // the one cause when it is
};

// Parses a `weather` value. "states" (at least one), the "name" of a state and the "state" of a
// step are required; every other member is optional, with its default in world. An unknown member
// is ignored. One malformed member makes the whole weather malformed.
[[nodiscard]] WeatherParse weather_from_json(const nlohmann::json& value);

} // namespace aurore::scene_io
