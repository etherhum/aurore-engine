#pragma once

#include <aurore/world/sky_settings.hpp>
#include <aurore/world/time_of_day.hpp>

#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace aurore::scene_io {

// The scene file's `exposure` object: {"ev100", "adaptive", "min_ev100", "max_ev100",
// "compensation", "brighten_speed", "darken_speed"}.
[[nodiscard]] nlohmann::json exposure_settings_to_json(const world::ExposureSettings& settings);
// The scene file's `sky` object: {"aerosol_density", "ground_albedo"}.
[[nodiscard]] nlohmann::json sky_settings_to_json(const world::SkySettings& settings);
// The scene file's `time_of_day` object: {"hour", "passes", "day_minutes",
// "noon_elevation_degrees", "north_degrees", "moon_phase"}.
[[nodiscard]] nlohmann::json time_of_day_to_json(const world::TimeOfDay& settings);

struct ExposureParse {
    std::optional<world::ExposureSettings> settings; // empty when the value is malformed
    std::string error;                               // the one cause when it is
};
struct SkyParse {
    std::optional<world::SkySettings> settings; // empty when the value is malformed
    std::string error;                          // the one cause when it is
};
struct TimeOfDayParse {
    std::optional<world::TimeOfDay> settings; // empty when the value is malformed
    std::string error;                        // the one cause when it is
};

// Parses an `exposure` value: an object whose optional members lie in the ranges that
// world::ExposureSettings names, with `min_ev100` not above `max_ev100`.
// Anything else is malformed. Never throws.
[[nodiscard]] ExposureParse exposure_settings_from_json(const nlohmann::json& value);

// Parses a `sky` value: an object whose optional `aerosol_density` (default 1) is a finite number
// >= 0 and whose optional `ground_albedo` (default black) is three finite numbers in [0, 1].
// Anything else is malformed. Never throws.
[[nodiscard]] SkyParse sky_settings_from_json(const nlohmann::json& value);

// Parses a `time_of_day` value: an object whose optional members lie in the ranges that
// world::fields_of<world::TimeOfDay>() names. Anything else is malformed. Never throws.
[[nodiscard]] TimeOfDayParse time_of_day_from_json(const nlohmann::json& value);

} // namespace aurore::scene_io
