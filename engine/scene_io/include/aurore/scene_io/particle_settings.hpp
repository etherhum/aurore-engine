#pragma once

#include <aurore/world/particle_settings.hpp>

#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

namespace aurore::scene_io {

// The scene file's `particles` object: the members of world::ParticleSettings under their names, a
// colour as three numbers.
[[nodiscard]] nlohmann::json particle_settings_to_json(const world::ParticleSettings& settings);

struct ParticleParse {
    std::optional<world::ParticleSettings> settings; // empty when the value is malformed
    std::string error;                               // the one cause when it is
};

// Parses a `particles` value: an object whose members are each optional (the
// world::ParticleSettings default when absent) and, when present, in [0, 1]; an unknown member is
// ignored. Anything else is malformed.
[[nodiscard]] ParticleParse particle_settings_from_json(const nlohmann::json& value);

} // namespace aurore::scene_io
