#include <aurore/lighting/night_sky.hpp>

#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace aurore::lighting {

float moon_illuminance(const glm::vec3& to_sun, const glm::vec3& to_moon) noexcept {
    // The sun is so much farther away than the moon that the phase angle is what the two lack to
    // stand opposite.
    const float opposite = std::clamp(-glm::dot(to_sun, to_moon), -1.0F, 1.0F);
    const float phase = glm::degrees(std::acos(opposite));
    const float dimmer = (0.026F * phase) + (4.0e-9F * phase * phase * phase * phase);
    // The formula ends near a thin crescent, which has no light worth the name.
    return kFullMoonIlluminance * std::pow(10.0F, -0.4F * dimmer) *
           (1.0F - glm::smoothstep(150.0F, 180.0F, phase));
}

float moon_strength(float sun_elevation) noexcept {
    constexpr float kFull = kMoonKeyElevation - 3.0F;
    return 1.0F - glm::smoothstep(kFull, kMoonKeyElevation, sun_elevation);
}

float sky_lookup_scale(float elevation) noexcept {
    constexpr float kDoublingsPerDegree = 1.33F;
    constexpr float kStart = -1.0F;
    constexpr float kMost = 24.0F;
    return std::exp2(std::clamp((kStart - elevation) * kDoublingsPerDegree, 0.0F, kMost));
}

} // namespace aurore::lighting
