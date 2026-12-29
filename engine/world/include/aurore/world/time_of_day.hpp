#pragma once

// The scene's time of day (ADR-0059 Decisions 1 and 2, 0055:T001): saved as the optional root entry
// `time_of_day` of the scene format. With it the hour gives the direction of the sun, which is the
// first directional light, and of the moon. Without it the sun stands as its entity is turned.

#include <aurore/core/math.hpp>

#include <glm/gtc/quaternion.hpp>

namespace aurore::world {

inline constexpr float kHoursPerDay = 24.0F;
// The shortest and the longest day in Play (minutes).
inline constexpr float kMinDayMinutes = 0.5F;
inline constexpr float kMaxDayMinutes = 1440.0F;

// Days and nights are equally long: the sun rises in the east at 6 h, stands highest at 12 h and
// sets in the west at 18 h.
struct TimeOfDay {
    float hour = 12.0F;                   // [0, 24]; the hour at which Play starts
    bool passes = true;                   // whether the time passes in Play
    float day_minutes = 10.0F;            // how long a whole day takes in Play
    float noon_elevation_degrees = 55.0F; // the height of the sun at noon, in [5, 90]
    float north_degrees = 0.0F;           // north is -Z, turned by this about +Y; in [-360, 360]
    // How far the moon follows the sun, as a part of a day: 0 is a new moon beside it, 0.25 the
    // first quarter and 0.5 the full moon opposite.
    float moon_phase = 0.5F; // [0, 1]

    [[nodiscard]] friend bool operator==(const TimeOfDay&, const TimeOfDay&) = default;
};

// The hour in [0, 24), `seconds` after the start of Play. Equal for equal times. The authored hour
// when the time does not pass, or for a negative or non-finite time.
[[nodiscard]] double hour_at(const TimeOfDay& time, double seconds) noexcept;

// The unit vectors from the scene to the sun and to the moon at `hour`; continuous over a day.
[[nodiscard]] core::Vec3 direction_to_sun(const TimeOfDay& time, double hour) noexcept;
[[nodiscard]] core::Vec3 direction_to_moon(const TimeOfDay& time, double hour) noexcept;

// The rotation of a light that shines from the sun: its -Z axis is the way the light travels. It
// turns evenly with the hour, also through the zenith.
[[nodiscard]] glm::quat sun_rotation(const TimeOfDay& time, double hour) noexcept;

} // namespace aurore::world
