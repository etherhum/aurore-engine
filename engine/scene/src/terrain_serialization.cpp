#include <aurore/assets/asset_id.hpp>
#include <aurore/scene/component_serialization.hpp>
#include <aurore/scene/terrain.hpp>

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

namespace aurore::ecs {

namespace {

constexpr std::array<const char*, 4> kLayerMapKeys = {"base_color", "normal", "roughness",
                                                      "height"};

std::array<assets::AssetId*, 4> layer_maps(TerrainLayer& layer) noexcept {
    return {&layer.base_color, &layer.normal, &layer.roughness, &layer.height};
}

std::array<const assets::AssetId*, 4> layer_maps(const TerrainLayer& layer) noexcept {
    return {&layer.base_color, &layer.normal, &layer.roughness, &layer.height};
}

using Error = std::expected<void, std::string>;

std::string quoted(const char* key) {
    return std::string("\"") + key + "\"";
}

// Reads an optional float key into `out`; absent keeps the default.
Error read_float(const nlohmann::json& j, const char* key, float& out) {
    const auto field = j.find(key);
    if (field == j.end()) {
        return {};
    }
    if (!field->is_number()) {
        return std::unexpected(quoted(key) + " is not a number");
    }
    const double wide = field->get<double>();
    if (!std::isfinite(wide) ||
        std::fabs(wide) > static_cast<double>(std::numeric_limits<float>::max())) {
        return std::unexpected(quoted(key) + " is not finite");
    }
    out = static_cast<float>(wide);
    return {};
}

Error read_uint(const nlohmann::json& j, const char* key, std::uint32_t& out) {
    const auto field = j.find(key);
    if (field == j.end()) {
        return {};
    }
    // Text parses a non-negative integer as unsigned, a value built in code may be signed.
    if (!field->is_number_integer() ||
        (!field->is_number_unsigned() && field->get<std::int64_t>() < 0)) {
        return std::unexpected(quoted(key) + " is not a non-negative integer");
    }
    const auto wide = field->get<std::uint64_t>();
    if (wide > std::numeric_limits<std::uint32_t>::max()) {
        return std::unexpected(quoted(key) + " is too large");
    }
    out = static_cast<std::uint32_t>(wide);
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

Error read_asset(const nlohmann::json& j, const char* key, assets::AssetId& out) {
    const auto field = j.find(key);
    if (field == j.end() || field->is_null()) {
        return {};
    }
    if (!field->is_string()) {
        return std::unexpected(quoted(key) + " is not a string");
    }
    try {
        out = assets::AssetId::from_string(field->get<std::string>());
    } catch (const std::exception&) {
        return std::unexpected(quoted(key) + " is not a canonical UUID");
    }
    return {};
}

Error read_object(const nlohmann::json& j, const char* key, const nlohmann::json*& out) {
    out = nullptr;
    const auto field = j.find(key);
    if (field == j.end()) {
        return {};
    }
    if (!field->is_object()) {
        return std::unexpected(quoted(key) + " is not an object");
    }
    out = &*field;
    return {};
}

Error read_layer(const nlohmann::json& j, TerrainLayer& layer) {
    if (!j.is_object()) {
        return std::unexpected(std::string("a layer is not an object"));
    }
    const auto maps = layer_maps(layer);
    for (std::size_t i = 0; i < maps.size(); ++i) {
        if (auto result = read_asset(j, kLayerMapKeys[i], *maps[i]); !result) {
            return result;
        }
    }
    if (auto result = read_float(j, "tiling_meters", layer.tiling_meters); !result) {
        return result;
    }
    if (auto result = read_float(j, "blend_contrast", layer.blend_contrast); !result) {
        return result;
    }
    return read_bool(j, "triplanar", layer.triplanar);
}

Error read_rules(const nlohmann::json& j, TerrainRules& rules) {
    for (const auto& [key, value] :
         {std::pair{"rock_slope_min_degrees", &rules.rock_slope_min_degrees},
          std::pair{"rock_slope_max_degrees", &rules.rock_slope_max_degrees},
          std::pair{"grass_slope_min_degrees", &rules.grass_slope_min_degrees},
          std::pair{"grass_slope_max_degrees", &rules.grass_slope_max_degrees},
          std::pair{"grass_height_min", &rules.grass_height_min},
          std::pair{"grass_height_max", &rules.grass_height_max}}) {
        if (auto result = read_float(j, key, *value); !result) {
            return result;
        }
    }
    return {};
}

Error read_generator(const nlohmann::json& j, TerrainGenerator& generator) {
    if (auto result = read_uint(j, "seed", generator.seed); !result) {
        return result;
    }
    if (auto result = read_uint(j, "octaves", generator.octaves); !result) {
        return result;
    }
    for (const auto& [key, value] : {std::pair{"wavelength_meters", &generator.wavelength_meters},
                                     std::pair{"persistence", &generator.persistence},
                                     std::pair{"lacunarity", &generator.lacunarity}}) {
        if (auto result = read_float(j, key, *value); !result) {
            return result;
        }
    }
    return {};
}

Error read_settings(const nlohmann::json& j, Terrain& terrain) {
    if (auto result = read_uint(j, "sample_count", terrain.sample_count); !result) {
        return result;
    }
    if (auto result = read_float(j, "spacing", terrain.spacing); !result) {
        return result;
    }
    if (auto result = read_float(j, "height_scale", terrain.height_scale); !result) {
        return result;
    }
    if (const auto layers = j.find("layers"); layers != j.end()) {
        if (!layers->is_array() || layers->size() != kTerrainLayerCount) {
            return std::unexpected("\"layers\" is not an array of " +
                                   std::to_string(kTerrainLayerCount) + " layers");
        }
        for (std::size_t i = 0; i < kTerrainLayerCount; ++i) {
            if (auto result = read_layer(layers->at(i), terrain.layers[i]); !result) {
                return result;
            }
        }
    }
    const nlohmann::json* rules = nullptr;
    if (auto result = read_object(j, "rules", rules); !result) {
        return result;
    }
    if (rules != nullptr) {
        if (auto result = read_rules(*rules, terrain.rules); !result) {
            return result;
        }
    }
    const nlohmann::json* generator = nullptr;
    if (auto result = read_object(j, "generator", generator); !result) {
        return result;
    }
    if (generator != nullptr) {
        if (auto result = read_generator(*generator, terrain.generator); !result) {
            return result;
        }
    }
    return {};
}

} // namespace

void to_json(nlohmann::json& j, const Terrain& terrain) {
    nlohmann::json layers = nlohmann::json::array();
    for (const TerrainLayer& layer : terrain.layers) {
        nlohmann::json entry = {
            {"tiling_meters", layer.tiling_meters},
            {"blend_contrast", layer.blend_contrast},
            {"triplanar", layer.triplanar},
        };
        const auto maps = layer_maps(layer);
        for (std::size_t i = 0; i < maps.size(); ++i) {
            if (!maps[i]->is_null()) {
                entry[kLayerMapKeys[i]] = *maps[i];
            }
        }
        layers.push_back(std::move(entry));
    }
    const TerrainRules& rules = terrain.rules;
    const TerrainGenerator& generator = terrain.generator;
    j = nlohmann::json{
        {"sample_count", terrain.sample_count},
        {"spacing", terrain.spacing},
        {"height_scale", terrain.height_scale},
        {"layers", std::move(layers)},
        {"rules",
         {
             {"rock_slope_min_degrees", rules.rock_slope_min_degrees},
             {"rock_slope_max_degrees", rules.rock_slope_max_degrees},
             {"grass_slope_min_degrees", rules.grass_slope_min_degrees},
             {"grass_slope_max_degrees", rules.grass_slope_max_degrees},
             {"grass_height_min", rules.grass_height_min},
             {"grass_height_max", rules.grass_height_max},
         }},
        {"generator",
         {
             {"seed", generator.seed},
             {"octaves", generator.octaves},
             {"wavelength_meters", generator.wavelength_meters},
             {"persistence", generator.persistence},
             {"lacunarity", generator.lacunarity},
         }},
    };
    // The heights as little-endian bytes (the `.r16` layout), the weights as they are.
    nlohmann::json::binary_t::container_type heights(terrain.heights.size() * 2);
    for (std::size_t i = 0; i < terrain.heights.size(); ++i) {
        heights[2 * i] = static_cast<std::uint8_t>(terrain.heights[i] & 0xFFU);
        heights[(2 * i) + 1] = static_cast<std::uint8_t>(terrain.heights[i] >> 8U);
    }
    j["heights"] = nlohmann::json::binary(std::move(heights));
    j["weights"] = nlohmann::json::binary(
        nlohmann::json::binary_t::container_type(terrain.weights.begin(), terrain.weights.end()));
}

std::expected<Terrain, std::string> terrain_from_json(const nlohmann::json& j) {
    if (!j.is_object()) {
        return std::unexpected(std::string("not an object"));
    }
    Terrain terrain;
    if (auto result = read_settings(j, terrain); !result) {
        return std::unexpected(result.error());
    }
    if (auto result = scene::validate_terrain_settings(terrain); !result) {
        return std::unexpected(result.error());
    }
    const auto heights = j.find("heights");
    const auto weights = j.find("weights");
    if (heights == j.end() || !heights->is_binary()) {
        return std::unexpected(std::string("\"heights\" is missing or not binary data"));
    }
    if (weights == j.end() || !weights->is_binary()) {
        return std::unexpected(std::string("\"weights\" is missing or not binary data"));
    }
    const auto& height_bytes = heights->get_binary();
    if (height_bytes.size() % 2 != 0) {
        return std::unexpected(std::string("\"heights\" holds an odd number of bytes"));
    }
    terrain.heights.resize(height_bytes.size() / 2);
    for (std::size_t i = 0; i < terrain.heights.size(); ++i) {
        terrain.heights[i] = static_cast<std::uint16_t>(
            height_bytes[2 * i] | (static_cast<std::uint16_t>(height_bytes[(2 * i) + 1]) << 8U));
    }
    const auto& weight_bytes = weights->get_binary();
    terrain.weights.assign(weight_bytes.begin(), weight_bytes.end());
    if (auto result = scene::validate_terrain(terrain); !result) {
        return std::unexpected(result.error());
    }
    return terrain;
}

} // namespace aurore::ecs
