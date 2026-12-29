#include "aurore/world/time_of_day.hpp"

#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <numbers>

namespace aurore::world {

namespace {

constexpr double kSecondsPerMinute = 60.0;
constexpr double kDay = kHoursPerDay;

// The circle on which sun and moon go round: where it is highest, and where it rises.
struct Path {
    core::Vec3 noon;
    core::Vec3 east;
};

[[nodiscard]] Path path_of(const TimeOfDay& time) noexcept {
    const float elevation = glm::radians(time.noon_elevation_degrees);
    const glm::quat north =
        glm::angleAxis(glm::radians(time.north_degrees), core::Vec3{0.0F, 1.0F, 0.0F});
    return {.noon = north * core::Vec3{0.0F, std::sin(elevation), std::cos(elevation)},
            .east = north * core::Vec3{1.0F, 0.0F, 0.0F}};
}

// `days` after the highest point.
[[nodiscard]] core::Vec3 on_path(const Path& path, double days) noexcept {
    const double angle = days * 2.0 * std::numbers::pi;
    return glm::normalize((path.noon * static_cast<float>(std::cos(angle))) -
                          (path.east * static_cast<float>(std::sin(angle))));
}

[[nodiscard]] double days_after_noon(double hour) noexcept {
    return (hour / kDay) - 0.5;
}

} // namespace

double hour_at(const TimeOfDay& time, double seconds) noexcept {
    const double start = time.hour;
    const double passed = time.passes && std::isfinite(seconds) && seconds > 0.0
                              ? seconds * kDay / (time.day_minutes * kSecondsPerMinute)
                              : 0.0;
    return std::fmod(start + passed, kDay);
}

core::Vec3 direction_to_sun(const TimeOfDay& time, double hour) noexcept {
    return on_path(path_of(time), days_after_noon(hour));
}

core::Vec3 direction_to_moon(const TimeOfDay& time, double hour) noexcept {
    return on_path(path_of(time), days_after_noon(hour) - time.moon_phase);
}

glm::quat sun_rotation(const TimeOfDay& time, double hour) noexcept {
    const Path path = path_of(time);
    const core::Vec3 back = on_path(path, days_after_noon(hour)); // +Z, against the light
    const core::Vec3 right = glm::cross(path.noon, path.east);    // the axis of the circle
    return glm::normalize(glm::quat_cast(glm::mat3(right, glm::cross(back, right), back)));
}

} // namespace aurore::world
