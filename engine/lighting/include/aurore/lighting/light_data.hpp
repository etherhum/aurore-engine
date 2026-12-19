#pragma once

#include <aurore/gpu_layouts/lighting.hpp>

#include <cstdint>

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
};

} // namespace aurore::lighting
