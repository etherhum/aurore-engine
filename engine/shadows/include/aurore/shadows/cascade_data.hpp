#pragma once

#include <aurore/gpu_layouts/shadows.hpp>

#include <cstdint>

namespace aurore::shadows {

// The most cascades a frame has (a quality profile may use fewer) and the per-cascade GPU record
// (spec 0009 R1/R2), recomputed and uploaded every frame, defined in shaders/layouts/shadows.slang.
// The cascade selection scans far_split_depth, so it must match the CPU-side split computation
// exactly; the lit shaders scale their receivers' normal offset by texel_world_size (0038:T005b).
using gpu_layouts::kCascadeCount;
using gpu_layouts::ShadowCascadeData;

// The shadow map's default side in texels (a common one for cascaded shadow maps, research.md).
inline constexpr std::uint32_t kShadowMapResolution = 2048;

} // namespace aurore::shadows
