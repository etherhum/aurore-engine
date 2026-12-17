#include <aurore/core/asset_id.hpp>
#include <aurore/scene_io/component_serialization.hpp>
#include <aurore/scene_io/sidecars.hpp>
#include <aurore/world/vegetation.hpp>

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

namespace aurore::world {

namespace {

using Error = std::expected<void, std::string>;

std::string quoted(const char* key) {
    return std::string("\"") + key + "\"";
}

std::optional<float> as_float(const nlohmann::json& value) {
    if (!value.is_number()) {
        return std::nullopt;
    }
    const double wide = value.get<double>();
    if (!std::isfinite(wide) ||
        std::fabs(wide) > static_cast<double>(std::numeric_limits<float>::max())) {
        return std::nullopt;
    }
    return static_cast<float>(wide);
}

// Reads an optional float key into `out`; absent keeps the default.
Error read_float(const nlohmann::json& j, const char* key, float& out) {
    const auto field = j.find(key);
    if (field == j.end()) {
        return {};
    }
    const std::optional<float> value = as_float(*field);
    if (!value.has_value()) {
        return std::unexpected(quoted(key) + " is not a finite number");
    }
    out = *value;
    return {};
}

Error read_uint(const nlohmann::json& j, const char* key, std::uint32_t& out) {
    const auto field = j.find(key);
    if (field == j.end()) {
        return {};
    }
    // Text parses a non-negative integer as unsigned, a value built in code may be signed.
    if (!field->is_number_integer() ||
        (!field->is_number_unsigned() && field->get<std::int64_t>() < 0) ||
        field->get<std::uint64_t>() > std::numeric_limits<std::uint32_t>::max()) {
        return std::unexpected(quoted(key) + " is not a 32-bit non-negative integer");
    }
    out = static_cast<std::uint32_t>(field->get<std::uint64_t>());
    return {};
}

Error read_bool(const nlohmann::json& j, const char* key, bool& out) {
    const auto field = j.find(key);
    if (field == j.end()) {
        return {};
    }
    if (!field->is_boolean()) {
        return std::unexpected(quoted(key) + " is not a boolean");
    }
    out = field->get<bool>();
    return {};
}

Error read_string(const nlohmann::json& j, const char* key, std::string& out) {
    const auto field = j.find(key);
    if (field == j.end()) {
        return {};
    }
    if (!field->is_string()) {
        return std::unexpected(quoted(key) + " is not a string");
    }
    out = field->get<std::string>();
    return {};
}

Error read_asset(const nlohmann::json& j, const char* key, core::AssetId& out) {
    const auto field = j.find(key);
    if (field == j.end() || field->is_null()) {
        return {};
    }
    if (!field->is_string()) {
        return std::unexpected(quoted(key) + " is not a string");
    }
    try {
        out = core::AssetId::from_string(field->get<std::string>());
    } catch (const std::exception&) {
        return std::unexpected(quoted(key) + " is not a canonical UUID");
    }
    return {};
}

// Reads an optional array of `size` finite numbers into `out[0..size)`.
Error read_floats(const nlohmann::json& j, const char* key, float* out, std::size_t size) {
    const auto field = j.find(key);
    if (field == j.end()) {
        return {};
    }
    if (!field->is_array() || field->size() != size) {
        return std::unexpected(quoted(key) + " is not an array of " + std::to_string(size) +
                               " numbers");
    }
    for (std::size_t i = 0; i < size; ++i) {
        const std::optional<float> value = as_float((*field)[i]);
        if (!value.has_value()) {
            return std::unexpected(quoted(key) + " holds a value that is not a finite number");
        }
        out[i] = *value;
    }
    return {};
}

Error read_vec3(const nlohmann::json& j, const char* key, core::Vec3& out) {
    std::array<float, 3> values{out.x, out.y, out.z};
    if (auto result = read_floats(j, key, values.data(), values.size()); !result) {
        return result;
    }
    out = {values[0], values[1], values[2]};
    return {};
}

nlohmann::json vec3_json(const core::Vec3& value) {
    return {value.x, value.y, value.z};
}

nlohmann::json part_json(const PlantPart& part) {
    nlohmann::json j = {
        {"first_index", part.first_index},
        {"position", vec3_json(part.position)},
        {"rotation", {part.rotation.w, part.rotation.x, part.rotation.y, part.rotation.z}},
        {"scale", vec3_json(part.scale)},
    };
    if (!part.material.is_null()) {
        j["material"] = part.material;
    }
    return j;
}

Error read_part(const nlohmann::json& j, PlantPart& part) {
    if (!j.is_object()) {
        return std::unexpected(std::string("a part is not an object"));
    }
    if (auto result = read_uint(j, "first_index", part.first_index); !result) {
        return result;
    }
    if (auto result = read_asset(j, "material", part.material); !result) {
        return result;
    }
    if (auto result = read_vec3(j, "position", part.position); !result) {
        return result;
    }
    std::array<float, 4> rotation{part.rotation.w, part.rotation.x, part.rotation.y,
                                  part.rotation.z};
    if (auto result = read_floats(j, "rotation", rotation.data(), rotation.size()); !result) {
        return result;
    }
    part.rotation = glm::quat(rotation[0], rotation[1], rotation[2], rotation[3]);
    return read_vec3(j, "scale", part.scale);
}

nlohmann::json scatter_json(const PlantScatterRules& rules) {
    return {
        {"layer_density", rules.layer_density},
        {"slope_min_degrees", rules.slope_min_degrees},
        {"slope_max_degrees", rules.slope_max_degrees},
        {"height_min", rules.height_min},
        {"height_max", rules.height_max},
        {"scale_min", rules.scale_min},
        {"scale_max", rules.scale_max},
        {"min_spacing", rules.min_spacing},
        {"seed", rules.seed},
    };
}

Error read_scatter(const nlohmann::json& j, PlantScatterRules& rules) {
    if (!j.is_object()) {
        return std::unexpected(std::string("\"scatter\" is not an object"));
    }
    if (auto result =
            read_floats(j, "layer_density", rules.layer_density.data(), rules.layer_density.size());
        !result) {
        return result;
    }
    for (const auto& [key, value] :
         {std::pair{"slope_min_degrees", &rules.slope_min_degrees},
          std::pair{"slope_max_degrees", &rules.slope_max_degrees},
          std::pair{"height_min", &rules.height_min}, std::pair{"height_max", &rules.height_max},
          std::pair{"scale_min", &rules.scale_min}, std::pair{"scale_max", &rules.scale_max},
          std::pair{"min_spacing", &rules.min_spacing}}) {
        if (auto result = read_float(j, key, *value); !result) {
            return result;
        }
    }
    return read_uint(j, "seed", rules.seed);
}

nlohmann::json type_json(const PlantType& type) {
    nlohmann::json parts = nlohmann::json::array();
    for (const PlantPart& part : type.parts) {
        parts.push_back(part_json(part));
    }
    nlohmann::json trunk;
    to_json(trunk, type.trunk);
    nlohmann::json j = {
        {"name", type.name},
        {"parts", std::move(parts)},
        {"draw_distance", type.draw_distance},
        {"cast_shadows", type.cast_shadows},
        {"stiffness", type.stiffness},
        {"tree", type.tree},
        {"trunk", std::move(trunk)},
        {"scatter", scatter_json(type.scatter)},
    };
    if (!type.mesh.is_null()) {
        j["mesh"] = type.mesh;
    }
    return j;
}

Error read_type(const nlohmann::json& j, PlantType& type) {
    if (!j.is_object()) {
        return std::unexpected(std::string("a plant type is not an object"));
    }
    if (auto result = read_string(j, "name", type.name); !result) {
        return result;
    }
    if (auto result = read_asset(j, "mesh", type.mesh); !result) {
        return result;
    }
    if (const auto parts = j.find("parts"); parts != j.end()) {
        if (!parts->is_array()) {
            return std::unexpected(std::string("\"parts\" is not an array"));
        }
        if (parts->size() > world::kMaxPlantParts) {
            return std::unexpected("\"parts\" has more than " +
                                   std::to_string(world::kMaxPlantParts) + " entries");
        }
        type.parts.resize(parts->size());
        for (std::size_t i = 0; i < parts->size(); ++i) {
            if (auto result = read_part((*parts)[i], type.parts[i]); !result) {
                return result;
            }
        }
    }
    if (auto result = read_float(j, "draw_distance", type.draw_distance); !result) {
        return result;
    }
    if (auto result = read_bool(j, "cast_shadows", type.cast_shadows); !result) {
        return result;
    }
    if (auto result = read_float(j, "stiffness", type.stiffness); !result) {
        return result;
    }
    if (auto result = read_bool(j, "tree", type.tree); !result) {
        return result;
    }
    if (const auto trunk = j.find("trunk"); trunk != j.end()) {
        std::expected<Collider, std::string> collider = collider_from_json(*trunk);
        if (!collider) {
            return std::unexpected("\"trunk\": " + collider.error());
        }
        type.trunk = *collider;
    }
    if (const auto scatter = j.find("scatter"); scatter != j.end()) {
        if (auto result = read_scatter(*scatter, type.scatter); !result) {
            return result;
        }
    }
    return {};
}

nlohmann::json grass_json(const GrassSettings& grass) {
    return {
        {"enabled", grass.enabled},
        {"layer_density", grass.layer_density},
        {"height_min", grass.height_min},
        {"height_max", grass.height_max},
        {"width_min", grass.width_min},
        {"width_max", grass.width_max},
        {"color_variation", grass.color_variation},
        {"draw_distance", grass.draw_distance},
    };
}

Error read_grass(const nlohmann::json& j, GrassSettings& grass) {
    if (!j.is_object()) {
        return std::unexpected(std::string("\"grass\" is not an object"));
    }
    if (auto result = read_bool(j, "enabled", grass.enabled); !result) {
        return result;
    }
    if (auto result =
            read_floats(j, "layer_density", grass.layer_density.data(), grass.layer_density.size());
        !result) {
        return result;
    }
    for (const auto& [key, value] :
         {std::pair{"height_min", &grass.height_min}, std::pair{"height_max", &grass.height_max},
          std::pair{"width_min", &grass.width_min}, std::pair{"width_max", &grass.width_max},
          std::pair{"color_variation", &grass.color_variation},
          std::pair{"draw_distance", &grass.draw_distance}}) {
        if (auto result = read_float(j, key, *value); !result) {
            return result;
        }
    }
    return {};
}

} // namespace

void to_json(nlohmann::json& j, const Vegetation& vegetation) {
    nlohmann::json types = nlohmann::json::array();
    for (const PlantType& type : vegetation.plant_types) {
        types.push_back(type_json(type));
    }
    j = nlohmann::json{
        {"plant_types", std::move(types)},
        {"grass", grass_json(vegetation.grass)},
    };
    // The instances as the `.veg` file's bytes, which Scene::save writes as they are.
    std::vector<std::uint8_t> bytes = scene_io::encode_vegetation_instances(vegetation.instances);
    j["instances"] = nlohmann::json::binary(
        nlohmann::json::binary_t::container_type(bytes.begin(), bytes.end()));
}

std::expected<Vegetation, std::string> vegetation_from_json(const nlohmann::json& j) {
    if (!j.is_object()) {
        return std::unexpected(std::string("not an object"));
    }
    Vegetation vegetation;
    if (const auto types = j.find("plant_types"); types != j.end()) {
        if (!types->is_array()) {
            return std::unexpected(std::string("\"plant_types\" is not an array"));
        }
        if (types->size() > world::kMaxPlantTypes) {
            return std::unexpected("more than " + std::to_string(world::kMaxPlantTypes) +
                                   " plant types");
        }
        vegetation.plant_types.resize(types->size());
        for (std::size_t i = 0; i < types->size(); ++i) {
            if (auto result = read_type((*types)[i], vegetation.plant_types[i]); !result) {
                return std::unexpected("plant type " + std::to_string(i) + ": " + result.error());
            }
        }
    }
    if (const auto grass = j.find("grass"); grass != j.end()) {
        if (auto result = read_grass(*grass, vegetation.grass); !result) {
            return std::unexpected(result.error());
        }
    }
    const auto instances = j.find("instances");
    if (instances == j.end() || !instances->is_binary()) {
        return std::unexpected(std::string("\"instances\" is missing or not binary data"));
    }
    const auto& bytes = instances->get_binary();
    auto decoded = scene_io::decode_vegetation_instances(
        std::span<const std::uint8_t>(bytes.data(), bytes.size()));
    if (!decoded) {
        return std::unexpected(std::move(decoded.error().message));
    }
    vegetation.instances = std::move(*decoded);
    if (auto result = world::validate_vegetation(vegetation); !result) {
        return std::unexpected(result.error());
    }
    return vegetation;
}

} // namespace aurore::world
