#pragma once

#include <aurore/world/fog_settings.hpp>

#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace aurore::scene_io {

// The scene file's `fog` object: {"density", "base_height", "height_falloff", "albedo",
// "anisotropy", "noise_strength", "noise_scale", "volumetric_distance"}. The noise drifts with the
// scene's wind (world::WindSettings::velocity), which replaces scene format version 4's `fog.wind`
// (ADR-0037 section 5).
[[nodiscard]] nlohmann::json fog_settings_to_json(const world::FogSettings& settings);

struct FogParse {
    std::optional<world::FogSettings> settings; // empty when the value is malformed
    std::string error;                          // the one cause when it is
};

// Parses a `fog` value: an object whose members are each optional (the world::FogSettings default
// when absent) and, when present, a finite number in the member's range (`albedo` three numbers in
// [0, 1]); an unknown member is ignored. Anything else is malformed. Never throws.
[[nodiscard]] FogParse fog_settings_from_json(const nlohmann::json& value);

} // namespace aurore::scene_io
