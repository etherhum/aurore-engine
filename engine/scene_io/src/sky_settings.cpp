#include <aurore/scene_io/sky_settings.hpp>

#include <cmath>
#include <nlohmann/json.hpp>

namespace aurore::scene_io {

namespace {

// A finite JSON number as a float; nullopt for anything else (as environment_settings.cpp).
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

nlohmann::json exposure_settings_to_json(const world::ExposureSettings& settings) {
    nlohmann::json json = nlohmann::json::object();
    json["ev100"] = settings.ev100;
    return json;
}

nlohmann::json sky_settings_to_json(const world::SkySettings& settings) {
    nlohmann::json json = nlohmann::json::object();
    json["aerosol_density"] = settings.aerosol_density;
    json["ground_albedo"] = {settings.ground_albedo[0], settings.ground_albedo[1],
                             settings.ground_albedo[2]};
    return json;
}

ExposureParse exposure_settings_from_json(const nlohmann::json& value) {
    if (!value.is_object()) {
        return {.settings = std::nullopt, .error = "the exposure entry is not an object"};
    }
    world::ExposureSettings settings;
    if (const auto ev100 = value.find("ev100"); ev100 != value.end()) {
        const std::optional<float> number = finite_number(*ev100);
        if (!number.has_value() || *number < core::kMinEv100 || *number > core::kMaxEv100) {
            return {.settings = std::nullopt,
                    .error = "the exposure ev100 is not a number in [-20, 40]"};
        }
        settings.ev100 = *number;
    }
    return {.settings = settings, .error = {}};
}

SkyParse sky_settings_from_json(const nlohmann::json& value) {
    if (!value.is_object()) {
        return {.settings = std::nullopt, .error = "the sky entry is not an object"};
    }
    world::SkySettings settings;
    if (const auto density = value.find("aerosol_density"); density != value.end()) {
        const std::optional<float> number = finite_number(*density);
        if (!number.has_value() || *number < 0.0F) {
            return {.settings = std::nullopt,
                    .error = "the sky aerosol_density is not a finite number >= 0"};
        }
        settings.aerosol_density = *number;
    }
    if (const auto albedo = value.find("ground_albedo"); albedo != value.end()) {
        if (!albedo->is_array() || albedo->size() != settings.ground_albedo.size()) {
            return {.settings = std::nullopt,
                    .error = "the sky ground_albedo is not three numbers"};
        }
        for (std::size_t channel = 0; channel < settings.ground_albedo.size(); ++channel) {
            const std::optional<float> number = finite_number((*albedo)[channel]);
            if (!number.has_value() || *number < 0.0F || *number > 1.0F) {
                return {.settings = std::nullopt,
                        .error = "the sky ground_albedo has a value outside [0, 1]"};
            }
            settings.ground_albedo[channel] = *number;
        }
    }
    return {.settings = settings, .error = {}};
}

} // namespace aurore::scene_io
