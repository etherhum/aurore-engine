#pragma once

#include <aurore/gpu_layouts/shadows.hpp>

namespace aurore::shadows {

// The cascade count and the shadow map's side in texels (common defaults for cascaded shadow maps,
// research.md; easily adjusted, not an architectural ceiling) and the per-cascade GPU record (spec
// 0009 R1/R2), recomputed and uploaded every frame. All defined in shaders/layouts/shadows.slang.
// The cascade selection scans far_split_depth, so it must match the CPU-side split computation
// exactly; the lit shaders scale their receivers' normal offset by texel_world_size (0038:T005b).
using gpu_layouts::kCascadeCount;
using gpu_layouts::kShadowMapResolution;
using gpu_layouts::ShadowCascadeData;

} // namespace aurore::shadows
