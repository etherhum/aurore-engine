#include "fog_authoring.hpp"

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
bool clamp_fog(scene::FogSettings& fog) {
    bool finite =
        clamp_finite(fog.density, 0.0F, kMaxAuthoredFogDensity) && std::isfinite(fog.base_height) &&
        clamp_finite(fog.height_falloff, 0.0F, kMaxAuthoredFogHeightFalloff) &&
        clamp_finite(fog.anisotropy, -scene::kFogMaxAnisotropy, scene::kFogMaxAnisotropy) &&
        clamp_finite(fog.noise_strength, 0.0F, 1.0F) &&
        clamp_finite(fog.noise_scale, kMinAuthoredFogNoiseScale, kMaxAuthoredFogNoiseScale) &&
        clamp_finite(fog.volumetric_distance, scene::kFogMinVolumetricDistance,
                     scene::kFogMaxVolumetricDistance);
    for (float& channel : fog.albedo) {
        finite = finite && clamp_finite(channel, 0.0F, 1.0F);
    }
    for (const float axis : fog.wind) {
        finite = finite && std::isfinite(axis);
    }
    return finite;
}

} // namespace

void set_scene_fog(scene::Scene& scene, EditHistory& history,
                   const std::optional<scene::FogSettings>& after) {
    std::optional<scene::FogSettings> clamped = after;
    if (clamped.has_value() && !clamp_fog(*clamped)) {
        return;
    }
    const std::optional<scene::FogSettings> before = scene.fog();
    if (before == clamped) {
        return;
    }
    scene.set_fog(clamped);
    history.record_fog(before, clamped);
}

void enable_scene_fog(scene::Scene& scene, EditHistory& history, bool enabled) {
    if (!enabled) {
        set_scene_fog(scene, history, std::nullopt);
    } else if (!scene.fog().has_value()) {
        set_scene_fog(scene, history, scene::FogSettings{});
    }
}

} // namespace aurore::editor
