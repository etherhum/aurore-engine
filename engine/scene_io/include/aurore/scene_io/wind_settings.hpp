#pragma once

#include <aurore/world/wind_settings.hpp>

#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace aurore::scene_io {

// The scene file's `wind` object: {"velocity": [x, y, z], "gustiness": g}.
[[nodiscard]] nlohmann::json wind_settings_to_json(const world::WindSettings& settings);

struct WindParse {
    std::optional<world::WindSettings> settings; // empty when the value is malformed
    std::string error;                           // the one cause when it is
};

// Parses a `wind` value: an object whose members are each optional (the world::WindSettings default
// when absent) and, when present, `velocity` three finite numbers and `gustiness` a finite number
// in [0, 1]. Anything else is malformed. Never throws.
[[nodiscard]] WindParse wind_settings_from_json(const nlohmann::json& value);

} // namespace aurore::scene_io
