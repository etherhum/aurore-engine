#pragma once

#include <aurore/world/environment_settings.hpp>

#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace aurore::scene_io {

// The scene file's `environment` object: {"asset", "intensity", "yaw_degrees", "visible"}.
[[nodiscard]] nlohmann::json
environment_settings_to_json(const world::EnvironmentSettings& settings);

struct EnvironmentParse {
    std::optional<world::EnvironmentSettings> settings; // empty when the value is malformed
    std::string error;                                  // the one cause when it is
};

// Parses an `environment` value. `asset` must be a canonical, non-null id string; `intensity`
// (default core::kRelativeIntensityScale) a finite number >= 0; `yaw_degrees` (default 0) a finite
// number; `visible` (default false) a boolean; any other type, an extra non-object value or a
// missing `asset` is malformed. Never throws.
[[nodiscard]] EnvironmentParse environment_settings_from_json(const nlohmann::json& value);

} // namespace aurore::scene_io
