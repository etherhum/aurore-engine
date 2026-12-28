#include <aurore/lighting/light_data.hpp>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <numbers>

namespace aurore::lighting {

SpotCone spot_cone(float inner_angle_degrees, float outer_angle_degrees) noexcept {
    // In double: 1 - cos of half a degree is 4e-5.
    const auto cos_half = [](float whole_angle_degrees) {
        return std::cos(static_cast<double>(whole_angle_degrees) * std::numbers::pi / 360.0);
    };
    const double cos_outer = cos_half(outer_angle_degrees);
    const double sharpest = std::max((1.0 - cos_outer) * 0.01, 1.0e-7);
    const double scale = 1.0 / std::max(cos_half(inner_angle_degrees) - cos_outer, sharpest);
    return {.scale = static_cast<float>(scale), .offset = static_cast<float>(-cos_outer * scale)};
}

float point_light_attenuation(float distance, float range) noexcept {
    const float dist_over_range = std::clamp(distance / std::max(range, 1e-4F), 0.0F, 1.0F);
    const float window = dist_over_range * dist_over_range;
    const float fade = std::clamp(1.0F - (window * window), 0.0F, 1.0F);
    return fade * fade / ((distance * distance) + 1.0F);
}

float spot_light_falloff(const LightData& light, const glm::vec3& toward_light) noexcept {
    const glm::vec3 direction{light.direction[0], light.direction[1], light.direction[2]};
    const float edge = std::clamp(
        (glm::dot(direction, -toward_light) * light.cone_scale) + light.cone_offset, 0.0F, 1.0F);
    return edge * edge;
}

float punctual_light_attenuation(const LightData& light, const glm::vec3& toward_light,
                                 float distance) noexcept {
    const float attenuation = point_light_attenuation(distance, light.range);
    return light.type == static_cast<std::uint32_t>(LightType::Spot)
               ? attenuation * spot_light_falloff(light, toward_light)
               : attenuation;
}

} // namespace aurore::lighting
