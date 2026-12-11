#pragma once

#include <cstddef>
#include <cstdint>

namespace aurore::shadows {

// Provisional, honestly-documented, easily-adjusted constants (mirrors
// engine/lighting's kMaxLights precedent) - not an architectural ceiling.
// kCascadeCount = 4 and kShadowMapResolution = 2048 match common
// real-time-engine defaults for cascaded shadow maps (research.md).
inline constexpr std::uint32_t kCascadeCount = 4;
inline constexpr std::uint32_t kShadowMapResolution = 2048;

// GPU-side per-cascade block (spec 0009 R1/R2). Stored in a fixed-
// capacity storage buffer array (kCascadeCount entries), std430 layout
// - mirrors engine/lighting's LightData storage-buffer-array precedent
// (M8). Recomputed and re-uploaded once per frame (no caching, since the
// camera moves every frame - see spec.md's non-goals).
struct ShadowCascadeData {
    // Light-space view-projection matrix (column-major, matches this
    // codebase's existing Mat4 convention).
    float view_projection[16] = {
        1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F,
        0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F,
    };
    // This cascade's far view-space depth, used by the fragment shader's
    // cascade-selection scan (must exactly match the CPU-side split
    // computation - see plan.md's Risks section).
    float far_split_depth = 0.0F;
    // The world-space size of one shadow-map texel of this cascade (m, its framing sphere's
    // diameter over the resolution): the lit shaders scale their receivers' normal offset by it
    // (0038:T005b), so small casters shadow nearby ground while far cascades keep their offset.
    float texel_world_size = 0.0F;
    float _pad[2] = {0.0F, 0.0F}; // pad to 80 bytes (multiple of 16)
};

static_assert(sizeof(ShadowCascadeData) == 80);
static_assert(offsetof(ShadowCascadeData, view_projection) == 0);
static_assert(offsetof(ShadowCascadeData, far_split_depth) == 64);
static_assert(offsetof(ShadowCascadeData, texel_world_size) == 68);
static_assert(offsetof(ShadowCascadeData, _pad) == 72);

} // namespace aurore::shadows
