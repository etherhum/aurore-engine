#include "aurore/assets/material_asset.hpp"

#include <aurore/core/utf8.hpp>

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <system_error>
#include <utility>

#include "aurore/assets/asset_metadata.hpp"
#include "aurore/core/fs.hpp"

namespace aurore::assets {

namespace {

constexpr std::array<std::string_view, kTextureSlotCount> kSlotKeys = {
    "base_color", "normal", "roughness", "metallic", "occlusion"};

[[noreturn]] void fail(const std::string& message) {
    throw MaterialFileError(message);
}

float number_value(const nlohmann::json& value, const std::string& name) {
    if (!value.is_number()) {
        fail("'" + name + "' must be a number");
    }
    const double wide = value.get<double>();
    if (!std::isfinite(wide) ||
        std::fabs(wide) > static_cast<double>(std::numeric_limits<float>::max())) {
        fail("'" + name + "' is not a finite number");
    }
    return static_cast<float>(wide);
}

float optional_number(const nlohmann::json& object, const char* key, float fallback) {
    const auto it = object.find(key);
    return it == object.end() ? fallback : number_value(*it, key);
}

void check_range(float value, float minimum, float maximum, const std::string& name) {
    if (!std::isfinite(value)) {
        fail("'" + name + "' is not a finite number");
    }
    if (value < minimum || value > maximum) {
        fail("'" + name + "' is " + std::to_string(value) + ", outside [" +
             std::to_string(minimum) + ", " + std::to_string(maximum) + "]");
    }
}

// The JSON number of a float: the shortest decimal that reads back as the same float (so a file
// holds 0.1, not 0.10000000149011612), falling back to the exact double value if the double
// rounding of that text would ever change the float.
nlohmann::json float_to_json(float value) {
    std::array<char, 32> text{};
    const auto [end, ec] = std::to_chars(text.data(), text.data() + text.size(), value);
    if (ec == std::errc()) {
        const std::string shortest(text.data(), end);
        const double wide = std::strtod(shortest.c_str(), nullptr);
        if (static_cast<float>(wide) == value) {
            return wide;
        }
    }
    return static_cast<double>(value);
}

} // namespace

std::string_view alpha_mode_key(AlphaMode mode) noexcept {
    return mode == AlphaMode::Mask ? "mask" : "opaque";
}

std::string_view slot_key(TextureSlot slot) noexcept {
    return kSlotKeys[static_cast<std::size_t>(slot)];
}

void validate_material(const MaterialAsset& material) {
    for (std::size_t i = 0; i < material.base_color_factor.size(); ++i) {
        check_range(material.base_color_factor[i], 0.0F, 1.0F,
                    "base_color_factor[" + std::to_string(i) + "]");
    }
    check_range(material.roughness_factor, 0.0F, 1.0F, "roughness_factor");
    check_range(material.metallic_factor, 0.0F, 1.0F, "metallic_factor");
    check_range(material.normal_scale, 0.0F, std::numeric_limits<float>::max(), "normal_scale");
    check_range(material.occlusion_strength, 0.0F, 1.0F, "occlusion_strength");
    check_range(material.alpha_cutoff, 0.0F, 1.0F, "alpha_cutoff");
    check_range(material.translucency, 0.0F, 1.0F, "translucency");
}

namespace {

// A texture asset id of the `textures` object: a canonical UUID string that is not the null id.
core::AssetId parse_texture_id(const nlohmann::json& value, const std::string& name) {
    if (!value.is_string()) {
        fail("'" + name + "' must be a texture asset id string");
    }
    std::optional<core::AssetId> id;
    std::string malformed;
    try {
        id = core::AssetId::from_string(value.get<std::string>());
    } catch (const std::exception& e) {
        malformed = e.what();
    }
    if (!id) {
        std::string message = "'" + name;
        message += "' is not a valid asset id (";
        message += malformed;
        message += ")";
        fail(message);
    }
    if (id->is_null()) {
        fail("'" + name + "' is the null id; omit the key for no texture");
    }
    return *id;
}

} // namespace

MaterialAsset parse_material(const nlohmann::json& document) {
    if (!document.is_object()) {
        fail("the material file must be a JSON object");
    }
    const auto version = document.find("format_version");
    if (version == document.end() || !version->is_number_integer()) {
        fail("'format_version' must be an integer");
    }
    if (version->get<long long>() != kMaterialFormatVersion) {
        fail("unsupported material format_version " + std::to_string(version->get<long long>()) +
             " (this build reads " + std::to_string(kMaterialFormatVersion) + ")");
    }

    MaterialAsset material;
    const auto color = document.find("base_color_factor");
    if (color != document.end()) {
        if (!color->is_array() || color->size() != material.base_color_factor.size()) {
            fail("'base_color_factor' must be an array of 4 numbers");
        }
        for (std::size_t i = 0; i < material.base_color_factor.size(); ++i) {
            material.base_color_factor[i] =
                number_value((*color)[i], "base_color_factor[" + std::to_string(i) + "]");
        }
    }
    material.roughness_factor = optional_number(document, "roughness_factor", 1.0F);
    material.metallic_factor = optional_number(document, "metallic_factor", 1.0F);
    material.normal_scale = optional_number(document, "normal_scale", 1.0F);
    material.occlusion_strength = optional_number(document, "occlusion_strength", 1.0F);

    const auto alpha_mode = document.find("alpha_mode");
    if (alpha_mode != document.end()) {
        if (!alpha_mode->is_string()) {
            fail("'alpha_mode' must be \"opaque\" or \"mask\"");
        }
        const std::string mode = alpha_mode->get<std::string>();
        if (mode == "opaque") {
            material.alpha_mode = AlphaMode::Opaque;
        } else if (mode == "mask") {
            material.alpha_mode = AlphaMode::Mask;
        } else {
            fail("'alpha_mode' is \"" + mode + "\", expected \"opaque\" or \"mask\"");
        }
    }
    material.alpha_cutoff = optional_number(document, "alpha_cutoff", 0.5F);
    const auto double_sided = document.find("double_sided");
    if (double_sided != document.end()) {
        if (!double_sided->is_boolean()) {
            fail("'double_sided' must be true or false");
        }
        material.double_sided = double_sided->get<bool>();
    }
    material.translucency = optional_number(document, "translucency", 0.0F);

    const auto textures = document.find("textures");
    if (textures != document.end()) {
        if (!textures->is_object()) {
            fail("'textures' must be an object");
        }
        for (std::size_t slot = 0; slot < kTextureSlotCount; ++slot) {
            const std::string key(kSlotKeys[slot]);
            const auto entry = textures->find(key);
            if (entry != textures->end()) {
                material.textures[slot] = parse_texture_id(*entry, "textures." + key);
            }
        }
    }

    validate_material(material);
    return material;
}

MaterialAsset load_material_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        fail(core::to_utf8(path.filename()) + ": cannot open the material file");
    }
    nlohmann::json document;
    std::string problem;
    try {
        document = nlohmann::json::parse(file);
    } catch (const std::exception& e) {
        problem = std::string("is not valid JSON: ") + e.what();
    }
    if (problem.empty()) {
        try {
            return parse_material(document);
        } catch (const MaterialFileError& e) {
            problem = e.what();
        }
    }
    fail(core::to_utf8(path.filename()) + ": " + problem);
}

std::string serialize_material(const MaterialAsset& material) {
    validate_material(material);
    nlohmann::json document;
    document["format_version"] = kMaterialFormatVersion;
    nlohmann::json color = nlohmann::json::array();
    for (const float component : material.base_color_factor) {
        color.push_back(float_to_json(component));
    }
    document["base_color_factor"] = std::move(color);
    document["roughness_factor"] = float_to_json(material.roughness_factor);
    document["metallic_factor"] = float_to_json(material.metallic_factor);
    document["normal_scale"] = float_to_json(material.normal_scale);
    document["occlusion_strength"] = float_to_json(material.occlusion_strength);
    const MaterialAsset defaults;
    if (material.alpha_mode != defaults.alpha_mode) {
        document["alpha_mode"] = std::string(alpha_mode_key(material.alpha_mode));
    }
    if (material.alpha_cutoff != defaults.alpha_cutoff) {
        document["alpha_cutoff"] = float_to_json(material.alpha_cutoff);
    }
    if (material.double_sided != defaults.double_sided) {
        document["double_sided"] = material.double_sided;
    }
    if (material.translucency != defaults.translucency) {
        document["translucency"] = float_to_json(material.translucency);
    }
    nlohmann::json textures = nlohmann::json::object();
    for (std::size_t slot = 0; slot < kTextureSlotCount; ++slot) {
        if (!material.textures[slot].is_null()) {
            textures[std::string(kSlotKeys[slot])] = material.textures[slot].to_string();
        }
    }
    document["textures"] = std::move(textures);
    return document.dump(2) + "\n";
}

void write_material_file(const std::filesystem::path& path, const MaterialAsset& material) {
    // The material API keeps its exceptions until a task converts the material module (ADR-0042
    // Decision 4: other modules convert when a task touches them).
    if (auto written = core::fs::write_atomic(path, serialize_material(material)); !written) {
        throw std::runtime_error("write_material_file: " + written.error().message);
    }
}

} // namespace aurore::assets
