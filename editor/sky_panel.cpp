#include "sky_panel.hpp"

#include <aurore/core/light_units.hpp>

#include <algorithm>
#include <imgui.h>
#include <optional>

#include "fog_authoring.hpp"
#include "sky_authoring.hpp"

namespace aurore::editor {

namespace {

// A drag or a typed value brackets a history interaction so it is one undo step; `apply` runs
// after the interaction was opened (the same bracket as the Environment section).
template <typename Apply>
void drag_edit(scene_io::Scene& scene, EditHistory& history, bool changed, Apply&& apply) {
    if (ImGui::IsItemActivated()) {
        history.begin_environment_edit(scene.registry());
    }
    if (changed) {
        apply();
    }
    if (ImGui::IsItemDeactivated()) {
        history.end_environment_edit();
    }
}

} // namespace

void draw_sky_section(scene_io::Scene& scene, EditHistory& history) {
    ImGui::Begin("Scene");
    if (ImGui::CollapsingHeader("Sky and exposure", ImGuiTreeNodeFlags_DefaultOpen)) {
        float ev100 = scene.exposure().ev100;
        const bool ev_changed =
            ImGui::DragFloat("Exposure (EV100)##sky", &ev100, 0.05F, core::kMinEv100,
                             core::kMaxEv100, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        drag_edit(scene, history, ev_changed,
                  [&] { set_scene_exposure(scene, history, world::ExposureSettings{ev100}); });
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Higher values darken the lit view (15: a sunny day, about 9: "
                              "an interior).");
        }

        bool sky_on = scene.sky().has_value();
        if (ImGui::Checkbox("Computed sky##sky", &sky_on)) {
            enable_scene_sky(scene, history, sky_on);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Draws the sky from the sun and the atmosphere and lights the scene "
                              "with it, in place of the environment image.");
        }

        if (const std::optional<world::SkySettings> current = scene.sky(); current.has_value()) {
            world::SkySettings edited = *current;

            float aerosol = edited.aerosol_density;
            const bool aerosol_changed =
                ImGui::DragFloat("Aerosol density##sky", &aerosol, std::max(0.01F, aerosol * 0.01F),
                                 0.0F, kMaxAuthoredAerosolDensity, "%.2f",
                                 ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
            drag_edit(scene, history, aerosol_changed, [&] {
                edited.aerosol_density = aerosol;
                set_scene_sky(scene, history, edited);
            });
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Haze: 1 is the Earth's; hundreds to thousands haze a "
                                  "courtyard.");
            }

            float albedo[3] = {edited.ground_albedo[0], edited.ground_albedo[1],
                               edited.ground_albedo[2]};
            const bool albedo_changed =
                ImGui::ColorEdit3("Ground albedo##sky", albedo,
                                  ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoPicker);
            drag_edit(scene, history, albedo_changed, [&] {
                edited.ground_albedo = {albedo[0], albedo[1], albedo[2]};
                set_scene_sky(scene, history, edited);
            });

            ImGui::TextDisabled("The sun is the first directional light: rotate it to move the "
                                "sun.");
            if (scene.environment().has_value()) {
                ImGui::TextDisabled("The computed sky replaces the environment above.");
            }
        }
    }
    // A safety net for the history bracket: no widget is held, so no drag can still be open.
    if (history.environment_edit_open() && !ImGui::IsAnyItemActive()) {
        history.end_environment_edit();
    }
    ImGui::End();
}

void draw_fog_section(scene_io::Scene& scene, EditHistory& history) {
    ImGui::Begin("Scene");
    if (ImGui::CollapsingHeader("Volumetric fog", ImGuiTreeNodeFlags_DefaultOpen)) {
        bool fog_on = scene.fog().has_value();
        if (ImGui::Checkbox("Volumetric fog##fog", &fog_on)) {
            enable_scene_fog(scene, history, fog_on);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("A height fog lit by the sun, its shadows, the sky and the point "
                              "lights, volumetric near the camera.");
        }

        if (const std::optional<world::FogSettings> current = scene.fog(); current.has_value()) {
            world::FogSettings edited = *current;
            // One drag of `value` edits one member of `edited` and writes the whole fog.
            const auto drag = [&](const char* label, float* value, float speed, float low,
                                  float high, const char* format, ImGuiSliderFlags flags,
                                  const char* tooltip) {
                const bool changed = ImGui::DragFloat(label, value, speed, low, high, format,
                                                      ImGuiSliderFlags_AlwaysClamp | flags);
                drag_edit(scene, history, changed, [&] { set_scene_fog(scene, history, edited); });
                if (tooltip != nullptr && ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", tooltip);
                }
            };
            drag("Density (1/m)##fog", &edited.density, 0.0005F, 0.0F, kMaxAuthoredFogDensity,
                 "%.4f", ImGuiSliderFlags_Logarithmic,
                 "Extinction at and below the base height: 0.01 is light haze, 0.1 thick fog.");
            drag("Base height (m)##fog", &edited.base_height, 0.05F, -1000.0F, 1000.0F, "%.2f",
                 ImGuiSliderFlags_None, "The fog is constant below it and thins above it.");
            drag("Height falloff (1/m)##fog", &edited.height_falloff, 0.005F, 0.0F,
                 kMaxAuthoredFogHeightFalloff, "%.3f", ImGuiSliderFlags_Logarithmic,
                 "How fast the fog thins above the base height (0: the same everywhere).");

            const bool albedo_changed =
                ImGui::ColorEdit3("Albedo##fog", edited.albedo.data(),
                                  ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoPicker);
            drag_edit(scene, history, albedo_changed,
                      [&] { set_scene_fog(scene, history, edited); });

            drag("Anisotropy##fog", &edited.anisotropy, 0.005F, -world::kFogMaxAnisotropy,
                 world::kFogMaxAnisotropy, "%.3f", ImGuiSliderFlags_None,
                 "Forward scattering toward the light above 0 (bright halos around the sun "
                 "and the lamps).");
            drag("Noise strength##fog", &edited.noise_strength, 0.005F, 0.0F, 1.0F, "%.3f",
                 ImGuiSliderFlags_None, "How much the drifting noise breaks the fog up.");
            drag("Noise scale (m)##fog", &edited.noise_scale, 0.1F, kMinAuthoredFogNoiseScale,
                 kMaxAuthoredFogNoiseScale, "%.2f", ImGuiSliderFlags_Logarithmic,
                 "The size of the noise's features.");

            // The fog drifts with the scene's wind (ADR-0037 section 5), shared with the plants.
            world::WindSettings wind = scene.wind();
            const bool wind_changed = ImGui::DragFloat3("Wind (m/s)##fog", wind.velocity.data(),
                                                        0.05F, -100.0F, 100.0F, "%.2f");
            drag_edit(scene, history, wind_changed, [&] { set_scene_wind(scene, history, wind); });

            drag("Volumetric distance (m)##fog", &edited.volumetric_distance, 0.5F,
                 world::kFogMinVolumetricDistance, world::kFogMaxVolumetricDistance, "%.1f",
                 ImGuiSliderFlags_Logarithmic,
                 "The fog is volumetric (shafts, lamps) up to this distance and analytic beyond.");
        }
    }
    if (history.environment_edit_open() && !ImGui::IsAnyItemActive()) {
        history.end_environment_edit();
    }
    ImGui::End();
}

} // namespace aurore::editor
