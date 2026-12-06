#include "sky_authoring.hpp"

#include <aurore/core/light_units.hpp>

#include <algorithm>
#include <cmath>

namespace aurore::editor {

void set_scene_exposure(scene::Scene& scene, EditHistory& history,
                        const scene::ExposureSettings& after) {
    if (!std::isfinite(after.ev100)) {
        return;
    }
    const scene::ExposureSettings clamped{
        .ev100 = std::clamp(after.ev100, core::kMinEv100, core::kMaxEv100)};
    const scene::ExposureSettings before = scene.exposure();
    if (before == clamped) {
        return;
    }
    scene.set_exposure(clamped);
    history.record_exposure(before, clamped);
}

void set_scene_sky(scene::Scene& scene, EditHistory& history,
                   const std::optional<scene::SkySettings>& after) {
    std::optional<scene::SkySettings> clamped = after;
    if (clamped.has_value()) {
        if (!std::isfinite(clamped->aerosol_density)) {
            return;
        }
        clamped->aerosol_density =
            std::clamp(clamped->aerosol_density, 0.0F, kMaxAuthoredAerosolDensity);
        for (float& channel : clamped->ground_albedo) {
            if (!std::isfinite(channel)) {
                return;
            }
            channel = std::clamp(channel, 0.0F, 1.0F);
        }
    }
    const std::optional<scene::SkySettings> before = scene.sky();
    if (before == clamped) {
        return;
    }
    scene.set_sky(clamped);
    history.record_sky(before, clamped);
}

void enable_scene_sky(scene::Scene& scene, EditHistory& history, bool enabled) {
    if (!enabled) {
        set_scene_sky(scene, history, std::nullopt);
    } else if (!scene.sky().has_value()) {
        set_scene_sky(scene, history, scene::SkySettings{});
    }
}

} // namespace aurore::editor
