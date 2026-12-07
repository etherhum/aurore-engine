#include <aurore/scene/fog_settings.hpp>

#include <cmath>
#include <limits>
#include <nlohmann/json.hpp>

namespace aurore::scene {

namespace {

// A finite JSON number as a float; nullopt for anything else (as sky_settings.cpp).
std::optional<float> finite_number(const nlohmann::json& value) {
    if (!value.is_number()) {
        return std::nullopt;
    }
    const double number = value.get<double>();
    if (!std::isfinite(number) || std::abs(number) > 3.0e38) {
        return std::nullopt;
    }
    return static_cast<float>(number);
}

constexpr float kUnbounded = std::numeric_limits<float>::infinity();

// Reads the optional number `key` of `object` into `out` when it lies in [low, high] (and above
// `low` when `exclusive_low`); returns false when it is present and does not.
bool read_number(const nlohmann::json& object, const char* key, float low, float high,
                 bool exclusive_low, float& out) {
    const auto member = object.find(key);
    if (member == object.end()) {
        return true;
    }
    const std::optional<float> number = finite_number(*member);
    if (!number.has_value() || *number < low || *number > high ||
        (exclusive_low && *number <= low)) {
        return false;
    }
    out = *number;
    return true;
}

// Reads the optional three-number array `key` of `object` into `out` when every channel lies in
// [low, high]; returns false when it is present and does not.
bool read_triple(const nlohmann::json& object, const char* key, float low, float high,
                 std::array<float, 3>& out) {
    const auto member = object.find(key);
    if (member == object.end()) {
        return true;
    }
    if (!member->is_array() || member->size() != out.size()) {
        return false;
    }
    std::array<float, 3> values{};
    for (std::size_t channel = 0; channel < values.size(); ++channel) {
        const std::optional<float> number = finite_number((*member)[channel]);
        if (!number.has_value() || *number < low || *number > high) {
            return false;
        }
        values[channel] = *number;
    }
    out = values;
    return true;
}

FogParse malformed(const char* error) {
    return {.settings = std::nullopt, .error = error};
}

} // namespace

nlohmann::json fog_settings_to_json(const FogSettings& settings) {
    nlohmann::json json = nlohmann::json::object();
    json["density"] = settings.density;
    json["base_height"] = settings.base_height;
    json["height_falloff"] = settings.height_falloff;
    json["albedo"] = {settings.albedo[0], settings.albedo[1], settings.albedo[2]};
    json["anisotropy"] = settings.anisotropy;
    json["noise_strength"] = settings.noise_strength;
    json["noise_scale"] = settings.noise_scale;
    json["wind"] = {settings.wind[0], settings.wind[1], settings.wind[2]};
    json["volumetric_distance"] = settings.volumetric_distance;
    return json;
}

FogParse fog_settings_from_json(const nlohmann::json& value) {
    if (!value.is_object()) {
        return malformed("the fog entry is not an object");
    }
    FogSettings settings;
    if (!read_number(value, "density", 0.0F, kUnbounded, false, settings.density)) {
        return malformed("the fog density is not a finite number >= 0");
    }
    if (!read_number(value, "base_height", -kUnbounded, kUnbounded, false, settings.base_height)) {
        return malformed("the fog base_height is not a finite number");
    }
    if (!read_number(value, "height_falloff", 0.0F, kUnbounded, false, settings.height_falloff)) {
        return malformed("the fog height_falloff is not a finite number >= 0");
    }
    if (!read_triple(value, "albedo", 0.0F, 1.0F, settings.albedo)) {
        return malformed("the fog albedo is not three numbers in [0, 1]");
    }
    if (!read_number(value, "anisotropy", -kFogMaxAnisotropy, kFogMaxAnisotropy, false,
                     settings.anisotropy)) {
        return malformed("the fog anisotropy is not a number in [-0.99, 0.99]");
    }
    if (!read_number(value, "noise_strength", 0.0F, 1.0F, false, settings.noise_strength)) {
        return malformed("the fog noise_strength is not a number in [0, 1]");
    }
    if (!read_number(value, "noise_scale", 0.0F, kUnbounded, true, settings.noise_scale)) {
        return malformed("the fog noise_scale is not a finite number > 0");
    }
    if (!read_triple(value, "wind", -kUnbounded, kUnbounded, settings.wind)) {
        return malformed("the fog wind is not three finite numbers");
    }
    if (!read_number(value, "volumetric_distance", kFogMinVolumetricDistance,
                     kFogMaxVolumetricDistance, false, settings.volumetric_distance)) {
        return malformed("the fog volumetric_distance is not a number in [1, 1000]");
    }
    return {.settings = settings, .error = {}};
}

} // namespace aurore::scene
