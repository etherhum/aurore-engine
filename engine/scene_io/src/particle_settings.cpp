#include <aurore/scene_io/particle_settings.hpp>

#include <array>
#include <format>
#include <nlohmann/json.hpp>

#include "json_numbers.hpp"

namespace aurore::scene_io {

namespace {

using Particles = world::ParticleSettings;

struct Amount {
    const char* key;
    float Particles::* value;
};
constexpr std::array<Amount, 5> kAmounts{{
    {"dust", &Particles::dust},
    {"pollen", &Particles::pollen},
    {"leaves", &Particles::leaves},
    {"rain", &Particles::rain},
    {"snow", &Particles::snow},
}};

struct Color {
    const char* key;
    std::array<float, 3> Particles::* value;
};
constexpr std::array<Color, 2> kColors{{
    {"leaf_color_first", &Particles::leaf_color_first},
    {"leaf_color_second", &Particles::leaf_color_second},
}};

} // namespace

nlohmann::json particle_settings_to_json(const world::ParticleSettings& settings) {
    nlohmann::json json = nlohmann::json::object();
    for (const Amount& amount : kAmounts) {
        json[amount.key] = settings.*amount.value;
    }
    for (const Color& color : kColors) {
        json[color.key] = settings.*color.value;
    }
    return json;
}

ParticleParse particle_settings_from_json(const nlohmann::json& value) {
    if (!value.is_object()) {
        return {.settings = std::nullopt, .error = "the particles entry is not an object"};
    }
    world::ParticleSettings settings;
    for (const Amount& amount : kAmounts) {
        if (!read_number(value, amount.key, 0.0F, 1.0F, false, settings.*amount.value)) {
            return {.settings = std::nullopt,
                    .error = std::format("the particles {} is not a number in [0, 1]", amount.key)};
        }
    }
    for (const Color& color : kColors) {
        if (!read_triple(value, color.key, 0.0F, 1.0F, settings.*color.value)) {
            return {.settings = std::nullopt,
                    .error =
                        std::format("the particles {} is not three numbers in [0, 1]", color.key)};
        }
    }
    return {.settings = settings, .error = {}};
}

} // namespace aurore::scene_io
