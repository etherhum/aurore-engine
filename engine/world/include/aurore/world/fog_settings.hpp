#pragma once

// The scene-level volumetric height fog (ADR-0034 sections 3 and 7, 0036:T001a): plain data saved
// as the optional root entry `fog` of scene format version 3; its presence turns the fog on. The
// renderer turns it into lighting::FogParams. World is independent of lighting.
// tests/test_fog.cpp checks that the defaults and ranges agree with lighting::FogSettings.

#include <array>

namespace aurore::world {

inline constexpr float kFogMaxAnisotropy = 0.99F;
inline constexpr float kFogMinVolumetricDistance = 1.0F;    // m
inline constexpr float kFogMaxVolumetricDistance = 1000.0F; // m

struct FogSettings {
    // Extinction (1/m) at and below the base height; finite, >= 0.
    float density = 0.01F;
    // Height (m) above which the density falls off; finite.
    float base_height = 0.0F;
    // Exponential falloff (1/m) of the density above the base height; finite, >= 0.
    float height_falloff = 0.1F;
    // Single-scattering albedo per linear RGB channel, each in [0, 1].
    std::array<float, 3> albedo{1.0F, 1.0F, 1.0F};
    // Henyey-Greenstein asymmetry in [-kFogMaxAnisotropy, kFogMaxAnisotropy].
    float anisotropy = 0.2F;
    // How much the animated noise modulates the density, in [0, 1].
    float noise_strength = 0.5F;
    // The noise's feature size (m); finite, > 0.
    float noise_scale = 16.0F;
    // The far end of the froxel volume (m), in [kFogMinVolumetricDistance,
    // kFogMaxVolumetricDistance].
    float volumetric_distance = 128.0F;

    [[nodiscard]] friend bool operator==(const FogSettings&, const FogSettings&) = default;
};

} // namespace aurore::world
