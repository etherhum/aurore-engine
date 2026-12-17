#include <aurore/scene_io/wind_settings.hpp>

#include <cmath>
#include <nlohmann/json.hpp>

namespace aurore::scene_io {

namespace {

// A finite JSON number that fits a float; nullopt for anything else (as fog_settings.cpp).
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

WindParse malformed(const char* error) {
    return {.settings = std::nullopt, .error = error};
}

} // namespace

nlohmann::json wind_settings_to_json(const world::WindSettings& settings) {
    nlohmann::json json = nlohmann::json::object();
    json["velocity"] = {settings.velocity[0], settings.velocity[1], settings.velocity[2]};
    json["gustiness"] = settings.gustiness;
    return json;
}

WindParse wind_settings_from_json(const nlohmann::json& value) {
    if (!value.is_object()) {
        return malformed("not an object");
    }
    world::WindSettings settings;
    if (const auto velocity = value.find("velocity"); velocity != value.end()) {
        if (!velocity->is_array() || velocity->size() != settings.velocity.size()) {
            return malformed("\"velocity\" is not three numbers");
        }
        for (std::size_t axis = 0; axis < settings.velocity.size(); ++axis) {
            const std::optional<float> number = finite_number((*velocity)[axis]);
            if (!number.has_value()) {
                return malformed("\"velocity\" is not three finite numbers");
            }
            settings.velocity[axis] = *number;
        }
    }
    if (const auto gustiness = value.find("gustiness"); gustiness != value.end()) {
        const std::optional<float> number = finite_number(*gustiness);
        if (!number.has_value() || *number < 0.0F || *number > 1.0F) {
            return malformed("\"gustiness\" is not a number in [0, 1]");
        }
        settings.gustiness = *number;
    }
    return {.settings = settings, .error = {}};
}

} // namespace aurore::scene_io
