#pragma once

#include <aurore/world/sky_settings.hpp>

#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace aurore::scene_io {

// The scene file's `exposure` object: {"ev100"}.
[[nodiscard]] nlohmann::json exposure_settings_to_json(const world::ExposureSettings& settings);
// The scene file's `sky` object: {"aerosol_density", "ground_albedo"}.
[[nodiscard]] nlohmann::json sky_settings_to_json(const world::SkySettings& settings);

struct ExposureParse {
    std::optional<world::ExposureSettings> settings; // empty when the value is malformed
    std::string error;                               // the one cause when it is
};
struct SkyParse {
    std::optional<world::SkySettings> settings; // empty when the value is malformed
    std::string error;                          // the one cause when it is
};

// Parses an `exposure` value: an object whose optional `ev100` (default 15) is a number in
// [core::kMinEv100, core::kMaxEv100].
// Anything else is malformed. Never throws.
[[nodiscard]] ExposureParse exposure_settings_from_json(const nlohmann::json& value);

// Parses a `sky` value: an object whose optional `aerosol_density` (default 1) is a finite number
// >= 0 and whose optional `ground_albedo` (default black) is three finite numbers in [0, 1].
// Anything else is malformed. Never throws.
[[nodiscard]] SkyParse sky_settings_from_json(const nlohmann::json& value);

} // namespace aurore::scene_io
