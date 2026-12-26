#pragma once

#include <aurore/world/cloud_settings.hpp>

#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace aurore::scene_io {

// The scene file's `clouds` object: one number per member of world::CloudSettings, under its name.
[[nodiscard]] nlohmann::json cloud_settings_to_json(const world::CloudSettings& settings);

struct CloudParse {
    std::optional<world::CloudSettings> settings; // empty when the value is malformed
    std::string error;                            // the one cause when it is
};

// Parses a `clouds` value: an object whose members are each optional (the world::CloudSettings
// default when absent) and, when present, a finite number in the member's range; an unknown member
// is ignored. Anything else is malformed.
[[nodiscard]] CloudParse cloud_settings_from_json(const nlohmann::json& value);

} // namespace aurore::scene_io
