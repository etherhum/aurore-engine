#include "environment_panel.hpp"

#include <aurore/core/light_units.hpp>

#include <algorithm>
#include <imgui.h>
#include <string>

#include "environment_authoring.hpp"

namespace aurore::editor {

namespace {

constexpr float kMaxIntensity =
    100.0F * core::kRelativeIntensityScale; // cd/m2 per unit, 100 x the default
constexpr float kMaxYawDegrees = 360.0F;

// Applies one widget's result: a drag or a typed value brackets a history interaction so it is
// one undo step; `apply` runs after the interaction was opened.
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

void draw_environment_section(scene_io::Scene& scene, EditHistory& history,
                              const assets::AssetCatalog& catalog,
                              const EnvironmentStatus& status) {
    ImGui::Begin("Scene");
    if (ImGui::CollapsingHeader("Environment", ImGuiTreeNodeFlags_DefaultOpen)) {
        const std::optional<world::EnvironmentSettings> current = scene.environment();
        const std::string preview =
            current.has_value() ? environment_asset_label(catalog, current->asset) : "None";
        if (ImGui::BeginCombo("Asset##environment", preview.c_str())) {
            if (ImGui::Selectable("None", !current.has_value())) {
                clear_scene_environment(scene, history);
            }
            for (const EnvironmentChoice& choice : environment_choices(catalog)) {
                const bool selected = current.has_value() && current->asset == choice.id;
                if (ImGui::Selectable(choice.name.c_str(), selected)) {
                    assign_scene_environment(scene, history, choice.id);
                }
            }
            ImGui::EndCombo();
        }

        if (current.has_value()) {
            world::EnvironmentSettings edited = *current;

            float intensity = edited.intensity;
            const bool intensity_changed =
                // Physical values are large (ADR-0033 section 5): the drag speed follows the value.
                ImGui::DragFloat("Intensity##environment", &intensity,
                                 std::max(1.0F, intensity * 0.005F), 0.0F, kMaxIntensity, "%.0f",
                                 ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoRoundToFormat);
            drag_edit(scene, history, intensity_changed, [&] {
                edited.intensity = std::max(intensity, 0.0F);
                set_scene_environment(scene, history, edited);
            });

            float yaw = edited.yaw_degrees;
            const bool yaw_changed =
                ImGui::DragFloat("Yaw (degrees)##environment", &yaw, 0.5F, -kMaxYawDegrees,
                                 kMaxYawDegrees, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            drag_edit(scene, history, yaw_changed, [&] {
                edited.yaw_degrees = yaw;
                set_scene_environment(scene, history, edited);
            });

            bool visible = edited.visible;
            if (ImGui::Checkbox("Show as background##environment", &visible)) {
                edited.visible = visible;
                set_scene_environment(scene, history, edited);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Draws the environment behind the scene in the Renderer tab "
                                  "(the Viewport tab keeps its flat background).");
            }
        }

        switch (status.state) {
        case EnvironmentStatus::State::None:
            ImGui::TextDisabled("No environment: the constant ambient light is used");
            break;
        case EnvironmentStatus::State::Ready:
            ImGui::TextDisabled("Environment built and lighting the Renderer view");
            break;
        case EnvironmentStatus::State::Failed:
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.75F, 0.2F, 1.0F));
            ImGui::TextWrapped("Not used (constant ambient light): %.*s",
                               static_cast<int>(status.message.size()), status.message.data());
            ImGui::PopStyleColor();
            break;
        }
    }
    // A safety net for the history bracket: no widget is held, so no drag can still be open.
    if (history.environment_edit_open() && !ImGui::IsAnyItemActive()) {
        history.end_environment_edit();
    }
    ImGui::End();
}

} // namespace aurore::editor
