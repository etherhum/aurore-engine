#include "sky_panel.hpp"

#include "fog_authoring.hpp"
#include "inspector_fields.hpp"
#include "kit/widgets.hpp"
#include "sky_authoring.hpp"

namespace aurore::editor {

void draw_sky_section(scene_io::Scene& scene, EditHistory& history) {
    if (!kit::section("Sky and exposure")) {
        return;
    }
    const kit::Scope id = kit::ids("sky");
    draw_setting_fields<world::ExposureSettings>(
        scene, history, [&] { return scene.exposure(); }, &set_scene_exposure);

    bool sky_on = scene.sky().has_value();
    if (kit::checkbox("Computed sky", sky_on)) {
        enable_scene_sky(scene, history, sky_on);
    }
    kit::tooltip("Draws the sky from the sun and the atmosphere and lights the scene "
                 "with it, in place of the environment image.");
    if (scene.sky().has_value()) {
        draw_setting_fields<world::SkySettings>(
            scene, history, [&] { return *scene.sky(); }, &set_scene_sky);
        kit::hint("The sun is the first directional light: rotate it to move the "
                  "sun.");
        if (scene.environment().has_value()) {
            kit::hint("The computed sky replaces the environment above.");
        }
    }
}

void draw_fog_section(scene_io::Scene& scene, EditHistory& history) {
    if (!kit::section("Volumetric fog")) {
        return;
    }
    const kit::Scope id = kit::ids("fog");
    bool fog_on = scene.fog().has_value();
    if (kit::checkbox("Volumetric fog", fog_on)) {
        enable_scene_fog(scene, history, fog_on);
    }
    kit::tooltip("A height fog lit by the sun, its shadows, the sky and the point "
                 "lights, volumetric near the camera.");
    if (scene.fog().has_value()) {
        draw_setting_fields<world::FogSettings>(
            scene, history, [&] { return *scene.fog(); }, &set_scene_fog);
        kit::hint("The fog drifts with the wind below.");
    }
}

void draw_wind_section(scene_io::Scene& scene, EditHistory& history) {
    if (!kit::section("Wind")) {
        return;
    }
    const kit::Scope id = kit::ids("wind");
    draw_setting_fields<world::WindSettings>(
        scene, history, [&] { return scene.wind(); }, &set_scene_wind);
    kit::hint("The plants and the grass bend in this wind; the fog drifts with it.");
}

} // namespace aurore::editor
