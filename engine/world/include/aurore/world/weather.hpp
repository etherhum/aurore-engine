#pragma once

// The scene's weather (ADR-0055 Decision 7, 0052:T002): saved as the optional root entry `weather`
// of the scene format. A scene without it uses its own clouds, fog, wind and particles.

#include <cstdint>
#include <string>
#include <vector>

#include "aurore/world/cloud_settings.hpp"
#include "aurore/world/fog_settings.hpp"
#include "aurore/world/particle_settings.hpp"
#include "aurore/world/wind_settings.hpp"

namespace aurore::world {

// The shortest change of weather (s): none is a jump.
inline constexpr float kMinWeatherTransition = 1.0F;

// What a weather sets. No clouds are a coverage of 0, and no fog is a density of 0.
struct WeatherConditions {
    CloudSettings clouds;
    FogSettings fog;
    WindSettings wind;
    ParticleSettings particles;

    [[nodiscard]] friend bool operator==(const WeatherConditions&,
                                         const WeatherConditions&) = default;
};

struct WeatherState {
    std::string name;
    WeatherConditions conditions;

    [[nodiscard]] friend bool operator==(const WeatherState&, const WeatherState&) = default;
};

// One step of the sequence: stays `hold` seconds in a state, then takes `transition` seconds to
// reach the state of the next step.
struct WeatherStep {
    std::uint32_t state = 0;  // an index of Weather::states
    float hold = 60.0F;       // s; finite, >= 0
    float transition = 30.0F; // s; finite, >= kMinWeatherTransition

    [[nodiscard]] friend bool operator==(const WeatherStep&, const WeatherStep&) = default;
};

struct Weather {
    std::vector<WeatherState> states; // at least one
    std::uint32_t current = 0;        // the state while no sequence runs
    // What Play follows from its start, again and again. Empty: the weather stays `current`.
    std::vector<WeatherStep> sequence;

    [[nodiscard]] friend bool operator==(const Weather&, const Weather&) = default;
};

// The weather of a scene that gets one: clear, few clouds, scattered, overcast, stormy with rain,
// and snow, with few clouds first and no sequence. Their winds blow the same way, and their fogs
// have the same volume.
[[nodiscard]] Weather ready_weather();

// Whether there is a state, and `current` and every step name one.
[[nodiscard]] bool weather_is_valid(const Weather& weather) noexcept;

// The conditions `seconds` after the start of the sequence, or those of the current state without
// one. Continuous in time, and equal for equal times. A negative or non-finite time is the start.
// `weather` must be valid.
[[nodiscard]] WeatherConditions weather_at(const Weather& weather, double seconds);

} // namespace aurore::world
