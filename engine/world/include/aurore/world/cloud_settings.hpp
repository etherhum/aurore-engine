#pragma once

// The scene's volumetric clouds (ADR-0055, 0052:T002): plain data saved as the optional root entry
// `clouds` of scene format version 7. They need the computed sky. The wind moves them
// (WindSettings::velocity). World is independent of lighting.

namespace aurore::world {

inline constexpr float kMaxCloudBaseHeight = 8000.0F; // m: the thin clouds lie there
inline constexpr float kMinCloudThickness = 50.0F;    // m
inline constexpr float kMaxCloudThickness = 8000.0F;  // m

// Every member is a number that a change of weather can blend.
struct CloudSettings {
    // The low layer. The part of the sky it covers, in [0, 1] (0: no clouds).
    float low_coverage = 0.4F;
    // The kind of its clouds, in [0, 1]: 0 flat, 0.5 heaped, 1 towering.
    float low_kind = 0.5F;
    // Its height above zero (m), in [0, kMaxCloudBaseHeight], and its thickness (m), in
    // [kMinCloudThickness, kMaxCloudThickness].
    float low_base_height = 1200.0F;
    float low_thickness = 1800.0F;
    // The high layer, the same.
    float high_coverage = 0.0F;
    float high_kind = 0.0F;
    float high_base_height = 4500.0F;
    float high_thickness = 800.0F;
    // The part of the sky that the thin clouds at kMaxCloudBaseHeight cover, in [0, 1].
    float thin_coverage = 0.0F;
    // Extinction (1/m) in the heart of a cloud of either layer; finite, >= 0.
    float density = 0.05F;

    [[nodiscard]] friend bool operator==(const CloudSettings&, const CloudSettings&) = default;
};

} // namespace aurore::world
