#include <aurore/scene_io/environment_settings.hpp>

#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace aurore::scene_io {

nlohmann::json environment_settings_to_json(const world::EnvironmentSettings& settings) {
    nlohmann::json json = nlohmann::json::object();
    json["asset"] = settings.asset.to_string();
    json["intensity"] = settings.intensity;
    json["yaw_degrees"] = settings.yaw_degrees;
    json["visible"] = settings.visible;
    return json;
}

namespace {

EnvironmentParse malformed(std::string error) {
    return {.settings = std::nullopt, .error = std::move(error)};
}

// A finite JSON number as a float; nullopt for anything else (a string, a boolean, null, an
// infinity or NaN cannot occur in JSON text but can in a value built in memory).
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

} // namespace

EnvironmentParse environment_settings_from_json(const nlohmann::json& value) {
    if (!value.is_object()) {
        return malformed("the environment entry is not an object");
    }
    world::EnvironmentSettings settings;

    const auto asset = value.find("asset");
    if (asset == value.end() || !asset->is_string()) {
        return malformed("the environment entry has no asset id string");
    }
    try {
        settings.asset = core::AssetId::from_string(asset->get<std::string>());
    } catch (const std::exception&) {
        return malformed("the environment asset id is not a canonical id");
    }
    if (settings.asset.is_null()) {
        return malformed("the environment asset id is the null id");
    }

    if (const auto intensity = value.find("intensity"); intensity != value.end()) {
        const std::optional<float> number = finite_number(*intensity);
        if (!number.has_value() || *number < 0.0F) {
            return malformed("the environment intensity is not a finite number >= 0");
        }
        settings.intensity = *number;
    }
    if (const auto yaw = value.find("yaw_degrees"); yaw != value.end()) {
        const std::optional<float> number = finite_number(*yaw);
        if (!number.has_value()) {
            return malformed("the environment yaw_degrees is not a finite number");
        }
        settings.yaw_degrees = *number;
    }
    if (const auto visible = value.find("visible"); visible != value.end()) {
        if (!visible->is_boolean()) {
            return malformed("the environment visible flag is not a boolean");
        }
        settings.visible = visible->get<bool>();
    }
    return {.settings = settings, .error = {}};
}

} // namespace aurore::scene_io
