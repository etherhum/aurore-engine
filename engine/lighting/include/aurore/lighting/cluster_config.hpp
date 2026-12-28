#pragma once

#include <aurore/gpu_layouts/lighting.hpp>

#include <cstdint>

namespace aurore::lighting {

// The clustered-forward limits shared with the shaders (shaders/layouts/lighting.slang): the live
// light cap, the grid (screen tiles X and Y, logarithmic depth slices Z; research.md Questions 1
// and 2) and the point lights and spots one cluster references. Compile-time constants, easily
// raised: not yet configurable per camera or quality tier.
using gpu_layouts::kClusterGridX;
using gpu_layouts::kClusterGridY;
using gpu_layouts::kClusterGridZ;
using gpu_layouts::kMaxLights;
using gpu_layouts::kMaxLightsPerCluster;

inline constexpr std::uint32_t kClusterCount = kClusterGridX * kClusterGridY * kClusterGridZ;
inline constexpr std::uint32_t kLightIndexListCapacity = kClusterCount * kMaxLightsPerCluster;

} // namespace aurore::lighting
