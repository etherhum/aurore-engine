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
            .wind = blend(from.wind, to.wind, weight)};
}

} // namespace aurore::world
