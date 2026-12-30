#include "sky_authoring.hpp"

#include <aurore/core/light_units.hpp>
#include <aurore/world/fields.hpp>

#include <algorithm>
#include <cmath>
#include <variant>

namespace aurore::editor {

void set_scene_exposure(scene_io::Scene& scene, EditHistory& history,
                        const world::ExposureSettings& after) {
    world::ExposureSettings clamped = after;
    for (const world::Field<world::ExposureSettings>& field :
         world::fields_of<world::ExposureSettings>()) {
        const auto* number = std::get_if<float world::ExposureSettings::*>(&field.member);
        if (number == nullptr) {
            continue;
        }
        float& value = clamped.**number;
        if (!std::isfinite(value)) {
            return;
        }
        value = std::clamp(value, field.valid.low, field.valid.high);
    }
    clamped.max_ev100 = std::max(clamped.max_ev100, clamped.min_ev100);
    const world::ExposureSettings before = scene.exposure();
    if (before == clamped) {
        return;
    }
    scene.set_exposure(clamped);
    history.record_exposure(before, clamped);
}

void set_scene_sky(scene_io::Scene& scene, EditHistory& history,
                   const std::optional<world::SkySettings>& after) {
    std::optional<world::SkySettings> clamped = after;
    if (clamped.has_value()) {
        if (!std::isfinite(clamped->aerosol_density)) {
            return;
        }
        clamped->aerosol_density =
            std::clamp(clamped->aerosol_density, 0.0F, world::kMaxAuthoredAerosolDensity);
        for (float& channel : clamped->ground_albedo) {
            if (!std::isfinite(channel)) {
                return;
            }
            channel = std::clamp(channel, 0.0F, 1.0F);
        }
    }
    const std::optional<world::SkySettings> before = scene.sky();
    if (before == clamped) {
        return;
    }
    scene.set_sky(clamped);
    history.record_sky(before, clamped);
}

void enable_scene_sky(scene_io::Scene& scene, EditHistory& history, bool enabled) {
    if (!enabled) {
        set_scene_sky(scene, history, std::nullopt);
    } else if (!scene.sky().has_value()) {
        set_scene_sky(scene, history, world::SkySettings{});
    }
}

} // namespace aurore::editor
