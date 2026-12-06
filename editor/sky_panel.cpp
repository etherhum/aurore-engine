#include "sky_panel.hpp"

#include <aurore/core/light_units.hpp>

#include <algorithm>
#include <imgui.h>
#include <optional>

#include "sky_authoring.hpp"

namespace aurore::editor {

namespace {

// A drag or a typed value brackets a history interaction so it is one undo step; `apply` runs
// after the interaction was opened (the same bracket as the Environment section).
template <typename Apply>
void drag_edit(scene::Scene& scene, EditHistory& history, bool changed, Apply&& apply) {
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

void draw_sky_section(scene::Scene& scene, EditHistory& history) {
    ImGui::Begin("Scene");
    if (ImGui::CollapsingHeader("Sky and exposure", ImGuiTreeNodeFlags_DefaultOpen)) {
        float ev100 = scene.exposure().ev100;
        const bool ev_changed =
            ImGui::DragFloat("Exposure (EV100)##sky", &ev100, 0.05F, core::kMinEv100,
                             core::kMaxEv100, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        drag_edit(scene, history, ev_changed,
                  [&] { set_scene_exposure(scene, history, scene::ExposureSettings{ev100}); });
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

        if (const std::optional<scene::SkySettings> current = scene.sky(); current.has_value()) {
            scene::SkySettings edited = *current;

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

} // namespace aurore::editor
