#pragma once

#include <aurore/gpu_layouts/lighting.hpp>

#include <cstdint>
#include <glm/vec3.hpp>

namespace aurore::lighting {

// The GPU records of the clustered lights (spec 0008 R1-R3), defined in
// shaders/layouts/lighting.slang: one LightData per live light (at most kMaxLights,
// cluster_config.hpp) and one ClusterLightRange per cluster, which only the culling pass writes.
using gpu_layouts::ClusterLightRange;
using gpu_layouts::LightData;

// LightData::type.
enum class LightType : std::uint32_t {
    Directional = gpu_layouts::kLightTypeDirectional,
    Point = gpu_layouts::kLightTypePoint,
    Spot = gpu_layouts::kLightTypeSpot,
};

// Whether the clusters hold this light: a point light or a spot.
[[nodiscard]] constexpr bool is_punctual(const LightData& light) noexcept {
    return light.type == static_cast<std::uint32_t>(LightType::Point) ||
           light.type == static_cast<std::uint32_t>(LightType::Spot);
}

// LightData's cone_scale and cone_offset.
struct SpotCone {
    float scale = 0.0F;
    float offset = 1.0F;
};

// The terms of a cone from its whole angles, in degrees. The falloff is 1 up to the inner angle and
// reaches 0 at the outer one. An inner angle equal to the outer one gives a sharp edge, whose width
// is a hundredth of the cone: glTF's fixed minimum would dim the middle of a cone below 5 degrees.
[[nodiscard]] SpotCone spot_cone(float inner_angle_degrees, float outer_angle_degrees) noexcept;

// The C++ twins of shaders/punctual_light.slang (ADR-0058 Decision 3).

// The windowed inverse square of a point light or a spot at `distance` (m) with `range` (m):
// saturate(1 - (d / r)^4)^2 / (d^2 + 1); zero at and beyond the range.
[[nodiscard]] float point_light_attenuation(float distance, float range) noexcept;

// The falloff between a spot's two cones, along the unit vector from the place to the light.
[[nodiscard]] float spot_light_falloff(const LightData& light,
                                       const glm::vec3& toward_light) noexcept;

// Both: what of the intensity of a point light or a spot reaches a place, in 1/m2.
[[nodiscard]] float punctual_light_attenuation(const LightData& light,
                                               const glm::vec3& toward_light,
                                               float distance) noexcept;

} // namespace aurore::lighting
