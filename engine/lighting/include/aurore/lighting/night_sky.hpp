#pragma once

// The night of a sky with a clock (ADR-0059 Decisions 3 and 4, 0055:T002): how bright the moon is,
// and when it takes over the light of the sun.

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace aurore::lighting {

// What a sky with a clock has besides its sun.
struct NightSky {
    glm::vec3 to_moon{0.0F, 1.0F, 0.0F};     // unit, from the scene
    glm::quat stars{1.0F, 0.0F, 0.0F, 0.0F}; // turns the stars, from a fixed place to the world
};

// The full moon's illuminance above the air as a part of the sun's: magnitude -12.73 against
// -26.74. That is 0.31 lux for a sun of 126,000 lux.
inline constexpr float kFullMoonIlluminance = 2.49e-6F;

// The moon's illuminance above the air as a part of the sun's, by its phase, which is the angle
// between the two: the magnitude is -12.73 + 0.026 a + 4e-9 a^4 for a phase angle of a degrees
// (Krisciunas and Schaefer 1991, eq. 9). It falls to nothing beside the sun.
[[nodiscard]] float moon_illuminance(const glm::vec3& to_sun, const glm::vec3& to_moon) noexcept;

// Below this height of the sun (degrees) the moon is the key light. No cloud in sight has any light
// of the sun left then, and the ground has had none for long.
inline constexpr float kMoonKeyElevation = -6.0F;

// How much of the moon's light the scene has while the sun is at `sun_elevation` (degrees): it
// comes in from kMoonKeyElevation on, over three degrees in which the twilight outshines it.
[[nodiscard]] float moon_strength(float sun_elevation) noexcept;

// AtmosphereParams::sun_lookup_scale of a source at `elevation` (degrees): the luminance of the sky
// falls by a factor of about 10 for each 2.5 degrees of a sun below the horizon.
[[nodiscard]] float sky_lookup_scale(float elevation) noexcept;

} // namespace aurore::lighting
