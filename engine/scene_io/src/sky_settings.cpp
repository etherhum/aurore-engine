#include <aurore/scene_io/sky_settings.hpp>
#include <aurore/world/fields.hpp>

#include <format>
#include <nlohmann/json.hpp>
#include <variant>

#include "json_numbers.hpp"

namespace aurore::scene_io {

nlohmann::json exposure_settings_to_json(const world::ExposureSettings& settings) {
    nlohmann::json json = nlohmann::json::object();
    json["ev100"] = settings.ev100;
    json["adaptive"] = settings.adaptive;
    json["min_ev100"] = settings.min_ev100;
    json["max_ev100"] = settings.max_ev100;
    json["compensation"] = settings.compensation;
    json["brighten_speed"] = settings.brighten_speed;
    json["darken_speed"] = settings.darken_speed;
    return json;
}

nlohmann::json time_of_day_to_json(const world::TimeOfDay& settings) {
    nlohmann::json json = nlohmann::json::object();
    json["hour"] = settings.hour;
    json["passes"] = settings.passes;
    json["day_minutes"] = settings.day_minutes;
    json["noon_elevation_degrees"] = settings.noon_elevation_degrees;
    json["north_degrees"] = settings.north_degrees;
    json["moon_phase"] = settings.moon_phase;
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
    if (const auto adaptive = value.find("adaptive"); adaptive != value.end()) {
        if (!adaptive->is_boolean()) {
            return {.settings = std::nullopt, .error = "the exposure adaptive is not a boolean"};
        }
        settings.adaptive = adaptive->get<bool>();
    }
    struct Number {
        const char* name;
        float low;
        float high;
        float& out;
    };
    for (const Number& number :
         {Number{"min_ev100", core::kMinEv100, core::kMaxEv100, settings.min_ev100},
          Number{"max_ev100", core::kMinEv100, core::kMaxEv100, settings.max_ev100},
          Number{"compensation", -10.0F, 10.0F, settings.compensation},
          Number{"brighten_speed", 0.05F, 100.0F, settings.brighten_speed},
          Number{"darken_speed", 0.05F, 100.0F, settings.darken_speed}}) {
        if (!read_number(value, number.name, number.low, number.high, false, number.out)) {
            return {.settings = std::nullopt,
                    .error = std::format("the exposure {} is not a number in [{}, {}]", number.name,
                                         number.low, number.high)};
        }
    }
    if (settings.min_ev100 > settings.max_ev100) {
        return {.settings = std::nullopt, .error = "the exposure min_ev100 is above its max_ev100"};
    }
    return {.settings = settings, .error = {}};
}

TimeOfDayParse time_of_day_from_json(const nlohmann::json& value) {
    if (!value.is_object()) {
        return {.settings = std::nullopt, .error = "the time_of_day entry is not an object"};
    }
    world::TimeOfDay settings;
    for (const world::Field<world::TimeOfDay>& field : world::fields_of<world::TimeOfDay>()) {
        if (const auto* flag = std::get_if<bool world::TimeOfDay::*>(&field.member)) {
            const auto member = value.find(field.name);
            if (member != value.end() && !member->is_boolean()) {
                return {.settings = std::nullopt,
                        .error = std::format("the time_of_day {} is not a boolean", field.name)};
            }
            settings.** flag = member != value.end() ? member->get<bool>() : settings.**flag;
        } else if (!read_number(value, field.name, field.valid.low, field.valid.high, false,
                                world::field_numbers(field, settings).front())) {
            return {.settings = std::nullopt,
                    .error = std::format("the time_of_day {} is not a number in [{}, {}]",
                                         field.name, field.valid.low, field.valid.high)};
        }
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
