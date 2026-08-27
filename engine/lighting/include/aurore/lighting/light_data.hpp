#pragma once

#include <cstddef>
#include <cstdint>

namespace aurore::lighting {

// GPU-side per-light block (spec 0008 R1). Stored in a fixed-capacity
// storage buffer array (kMaxLights entries, cluster_config.hpp),
// std430 layout (NOT std140 - this is a storage buffer array, unlike
// M7's single-instance LightParams uniform buffer, which this struct
// replaces entirely - see plan.md's Motivation/"replace, not extend").
enum class LightType : std::uint32_t {
    Directional = 0,
    Point = 1,
};

struct LightData {
    // World-space position (Point) or direction (Directional).
    float position_or_direction[3] = {0.0F, -1.0F, 0.0F};
    float range = 0.0F; // point-light range/radius; ignored for Directional
    float color[3] = {1.0F, 1.0F, 1.0F};
    float intensity = 1.0F;
    std::uint32_t type = static_cast<std::uint32_t>(LightType::Directional);
    float _pad[3] = {0.0F, 0.0F, 0.0F}; // pad to 48 bytes
};

static_assert(sizeof(LightData) == 48);
static_assert(offsetof(LightData, position_or_direction) == 0);
static_assert(offsetof(LightData, range) == 12);
static_assert(offsetof(LightData, color) == 16);
static_assert(offsetof(LightData, intensity) == 28);
static_assert(offsetof(LightData, type) == 32);
static_assert(offsetof(LightData, _pad) == 36);

// Cluster metadata, one entry per cluster cell (cluster_config.hpp's
// kClusterGridX * Y * Z grid), std430. Written only by the light-
// culling compute pass (spec 0008 R2/R3) - not CPU-writable, GPU-
// internal working data, not author-facing (unlike LightData).
struct ClusterLightRange {
    std::uint32_t offset = 0; // start index into the light index list
    std::uint32_t count = 0;  // number of point lights in this cluster
};

static_assert(sizeof(ClusterLightRange) == 8);
static_assert(offsetof(ClusterLightRange, offset) == 0);
static_assert(offsetof(ClusterLightRange, count) == 4);

} // namespace aurore::lighting
