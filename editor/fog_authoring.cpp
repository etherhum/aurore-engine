#include "fog_authoring.hpp"

#include <aurore/world/fields.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace aurore::editor {

namespace {

// Clamps `value` into [low, high]; false (and `value` untouched) when it is not finite.
bool clamp_finite(float& value, float low, float high) {
    if (!std::isfinite(value)) {
        return false;
    }
    value = std::clamp(value, low, high);
    return true;
}

// Brings `fog` into the range the scene loader accepts; false when a value is not finite.
bool clamp_fog(world::FogSettings& fog) {
    bool finite =
        clamp_finite(fog.density, 0.0F, world::kMaxAuthoredFogDensity) &&
        std::isfinite(fog.base_height) &&
        clamp_finite(fog.height_falloff, 0.0F, world::kMaxAuthoredFogHeightFalloff) &&
        clamp_finite(fog.anisotropy, -world::kFogMaxAnisotropy, world::kFogMaxAnisotropy) &&
        clamp_finite(fog.noise_strength, 0.0F, 1.0F) &&
        clamp_finite(fog.noise_scale, world::kMinAuthoredFogNoiseScale,
                     world::kMaxAuthoredFogNoiseScale) &&
        clamp_finite(fog.volumetric_distance, world::kFogMinVolumetricDistance,
                     world::kFogMaxVolumetricDistance);
    for (float& channel : fog.albedo) {
        finite = finite && clamp_finite(channel, 0.0F, 1.0F);
    }
    return finite;
}

} // namespace

void set_scene_fog(scene_io::Scene& scene, EditHistory& history,
                   const std::optional<world::FogSettings>& after) {
    std::optional<world::FogSettings> clamped = after;
    if (clamped.has_value() && !clamp_fog(*clamped)) {
        return;
    }
    const std::optional<world::FogSettings> before = scene.fog();
    if (before == clamped) {
        return;
    }
    scene.set_fog(clamped);
    history.record_fog(before, clamped);
}

void set_scene_wind(scene_io::Scene& scene, EditHistory& history,
                    const world::WindSettings& after) {
    world::WindSettings clamped = after;
    if (!clamp_finite(clamped.gustiness, 0.0F, 1.0F)) {
        return;
    }
    for (const float axis : clamped.velocity) {
        if (!std::isfinite(axis)) {
            return;
        }
    }
    const world::WindSettings before = scene.wind();
    if (before == clamped) {
        return;
    }
    scene.set_wind(clamped);
    history.record_wind(before, clamped);
}

void enable_scene_fog(scene_io::Scene& scene, EditHistory& history, bool enabled) {
    if (!enabled) {
        set_scene_fog(scene, history, std::nullopt);
    } else if (!scene.fog().has_value()) {
        set_scene_fog(scene, history, world::FogSettings{});
    }
}

} // namespace aurore::editor
