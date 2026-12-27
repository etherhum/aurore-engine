#include "aurore/world/weather.hpp"

#include <algorithm>
#include <cmath>
#include <span>

#include "aurore/world/fields.hpp"

namespace aurore::world {

namespace {

// Blends every number that the fields describe, so that a new one cannot be forgotten.
template <typename Owner> Owner blend(Owner from, Owner to, float weight) {
    Owner result = from;
    for (const Field<Owner>& field : fields_of<Owner>()) {
        const std::span<const float> start = field_numbers(field, from);
        const std::span<const float> end = field_numbers(field, to);
        const std::span<float> numbers = field_numbers(field, result);
        for (std::size_t i = 0; i < numbers.size(); ++i) {
            numbers[i] = std::lerp(start[i], end[i], weight);
        }
    }
    return result;
}

double duration(const WeatherStep& step) {
    return static_cast<double>(step.hold) + static_cast<double>(step.transition);
}

} // namespace

Weather ready_weather() {
    const auto fog = [](float density) {
        return FogSettings{.density = density,
                           .height_falloff = 0.01F,
                           .noise_strength = 0.3F,
                           .noise_scale = 32.0F};
    };
    const auto wind = [](float speed, float gustiness) {
        return WindSettings{.velocity = {speed, 0.0F, 0.0F}, .gustiness = gustiness};
    };
    return {.states = {{.name = "Clear",
                        .conditions = {.clouds = {.low_coverage = 0.0F,
                                                  .low_kind = 0.4F,
                                                  .low_base_height = 1400.0F,
                                                  .low_thickness = 1200.0F,
                                                  .thin_coverage = 0.15F},
                                       .fog = fog(0.0F),
                                       .wind = wind(1.5F, 0.15F),
                                       .particles = {}}},
                       {.name = "Few clouds",
                        .conditions = {.clouds = {.low_coverage = 0.2F,
                                                  .low_kind = 0.5F,
                                                  .low_base_height = 1400.0F,
                                                  .low_thickness = 1400.0F,
                                                  .thin_coverage = 0.25F},
                                       .fog = fog(0.0F),
                                       .wind = wind(3.0F, 0.25F),
                                       .particles = {}}},
                       {.name = "Scattered",
                        .conditions = {.clouds = {.low_coverage = 0.45F,
                                                  .low_kind = 0.55F,
                                                  .low_base_height = 1200.0F,
                                                  .low_thickness = 1800.0F,
                                                  .high_coverage = 0.2F,
                                                  .thin_coverage = 0.35F},
                                       .fog = fog(0.0002F),
                                       .wind = wind(5.0F, 0.35F),
                                       .particles = {}}},
                       {.name = "Overcast",
                        .conditions = {.clouds = {.low_coverage = 0.9F,
                                                  .low_kind = 0.45F,
                                                  .low_base_height = 900.0F,
                                                  .low_thickness = 900.0F,
                                                  .thin_coverage = 0.5F,
                                                  .density = 0.03F},
                                       .fog = fog(0.001F),
                                       .wind = wind(6.0F, 0.4F),
                                       .particles = {}}},
                       {.name = "Stormy",
                        .conditions = {.clouds = {.low_coverage = 1.0F,
                                                  .low_kind = 0.8F,
                                                  .low_base_height = 600.0F,
                                                  .low_thickness = 1500.0F,
                                                  .high_coverage = 0.5F,
                                                  .thin_coverage = 0.5F,
                                                  .density = 0.03F},
                                       .fog = fog(0.003F),
                                       .wind = wind(14.0F, 0.8F),
                                       .particles = {.rain = 0.8F}}},
                       {.name = "Snow",
                        .conditions = {.clouds = {.low_coverage = 0.95F,
                                                  .low_kind = 0.3F,
                                                  .low_base_height = 700.0F,
                                                  .low_thickness = 1000.0F,
                                                  .thin_coverage = 0.5F,
                                                  .density = 0.03F},
                                       .fog = fog(0.004F),
                                       .wind = wind(2.5F, 0.3F),
                                       .particles = {.snow = 0.7F}}}},
            .current = 1,
            .sequence = {}};
}

bool weather_is_valid(const Weather& weather) noexcept {
    return weather.current < weather.states.size() &&
           std::ranges::all_of(
               weather.sequence,
               [&](const WeatherStep& step) { return step.state < weather.states.size(); });
}

WeatherConditions weather_at(const Weather& weather, double seconds) {
    if (weather.sequence.empty()) {
        return weather.states[weather.current].conditions;
    }
    double total = 0.0;
    for (const WeatherStep& step : weather.sequence) {
        total += duration(step);
    }
    double time = std::isfinite(seconds) && seconds > 0.0 ? std::fmod(seconds, total) : 0.0;
    std::size_t index = 0;
    while (index + 1 < weather.sequence.size() && time >= duration(weather.sequence[index])) {
        time -= duration(weather.sequence[index]);
        ++index;
    }
    const WeatherStep& step = weather.sequence[index];
    const WeatherStep& next = weather.sequence[(index + 1) % weather.sequence.size()];
    const WeatherConditions& from = weather.states[step.state].conditions;
    if (time <= static_cast<double>(step.hold)) {
        return from;
    }
    const WeatherConditions& to = weather.states[next.state].conditions;
    const double part = std::min(
        (time - static_cast<double>(step.hold)) / static_cast<double>(step.transition), 1.0);
    // Starts and ends slowly.
    const auto weight = static_cast<float>(part * part * (3.0 - 2.0 * part));
    return {.clouds = blend(from.clouds, to.clouds, weight),
            .fog = blend(from.fog, to.fog, weight),
            .wind = blend(from.wind, to.wind, weight),
            .particles = blend(from.particles, to.particles, weight)};
}

} // namespace aurore::world
