#pragma once

#include <cstdint>

namespace aurore::lighting {

// Fixed upper bound on live lights (spec 0008 R1) - mirrors
// engine/materials's kMaxMaterials precedent (a generous, honestly-
// documented, easily-raised constant, not an architectural ceiling).
inline constexpr std::uint32_t kMaxLights = 64;

// Clustered forward-shading grid dimensions (spec 0008 R2, research.md
// Question 1/2): 2D screen tiles (X, Y) x logarithmic depth slices (Z).
// Compile-time constants for M8 - not yet configurable per-camera or
// per-quality-tier (a documented future-reconsideration point, not
// this milestone's job). kClusterGridX/Y mirror a 16:9 screen-tile
// aspect and kClusterGridZ's order of magnitude matches DOOM 2016's
// published clustered-forward figures (research.md).
inline constexpr std::uint32_t kClusterGridX = 16;
inline constexpr std::uint32_t kClusterGridY = 9;
inline constexpr std::uint32_t kClusterGridZ = 24;
inline constexpr std::uint32_t kClusterCount = kClusterGridX * kClusterGridY * kClusterGridZ;

// Max number of point lights any single cluster can reference in the
// light index list buffer - large enough not to visibly clip in the
// lighting_demo sample, small enough to keep the buffer size sane.
inline constexpr std::uint32_t kMaxLightsPerCluster = 32;
inline constexpr std::uint32_t kLightIndexListCapacity = kClusterCount * kMaxLightsPerCluster;

} // namespace aurore::lighting
