#define GLM_ENABLE_EXPERIMENTAL
#include "inspector_panel.hpp"

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/name.hpp>

#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>
#include <imgui.h>
#include <string>

#include "edit_history.hpp"
#include "entity_name.hpp"
#include "light_feed.hpp"

namespace aurore::editor {

namespace {

bool has_transform(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<ecs::Transform>(entity);
}

// Position/scale are edited directly; rotation is edited as Euler
// degrees (glm::eulerAngles/glm::quat(glm::vec3) round-trip) - "more
// suitable for human editing" than raw quaternion components, mirrors
// ImGuizmo's own documented DecomposeMatrixToComponents/
// RecomposeMatrixFromComponents convention (research.md Question 2).
// The transform widget whose interaction is open in the history (kNoWidget: none). Only the
// widget that opened an interaction may end it, so a neighbour's deactivation in the same
// frame cannot close the interaction that was just opened.
constexpr int kNoWidget = -1;
int g_open_widget = kNoWidget;

// Called right after a transform widget is submitted. One interaction (activation to
// deactivation; a drag or a typed value) is one history entry; `before_widget` is the
// Transform as it was before the widget could change it this frame.
void track_transform_widget(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                            int widget, const ecs::Transform& before_widget) {
    if (ImGui::IsItemActivated()) {
        history.begin_transform_edit(registry, entity, before_widget);
        g_open_widget = widget;
    }
    if (ImGui::IsItemDeactivated() && g_open_widget == widget) {
        history.end_transform_edit(registry);
        g_open_widget = kNoWidget;
    }
}

bool draw_transform_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history) {
    ecs::Transform& transform = registry.get<ecs::Transform>(entity);
    bool changed = false;

    ecs::Transform before = transform;
    changed |= ImGui::DragFloat3("Position", &transform.position.x, 0.05F);
    track_transform_widget(registry, entity, history, 0, before);

    before = transform;
    glm::vec3 euler_degrees = glm::degrees(glm::eulerAngles(transform.rotation));
    if (ImGui::DragFloat3("Rotation", &euler_degrees.x, 1.0F)) {
        transform.rotation = glm::quat(glm::radians(euler_degrees));
        changed = true;
    }
    track_transform_widget(registry, entity, history, 1, before);

    before = transform;
    changed |= ImGui::DragFloat3("Scale", &transform.scale.x, 0.05F, 0.0001F);
    track_transform_widget(registry, entity, history, 2, before);

    return changed;
}

bool has_light(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<ecs::Light>(entity);
}

// The Light widgets' ids in g_open_widget (the transform widgets use 0-2). Same rule as the
// transform widgets: one interaction (a drag or a typed value) is one history entry holding the
// Light as it was before the widget could change it this frame.
constexpr int kLightColorWidget = 10;
constexpr int kLightIntensityWidget = 11;
constexpr int kLightRangeWidget = 12;
constexpr int kLightShadowWidget = 13;

void track_light_widget(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                        int widget, const ecs::Light& before_widget) {
    if (ImGui::IsItemActivated()) {
        history.begin_light_edit(registry, entity, before_widget);
        g_open_widget = widget;
    }
    if (ImGui::IsItemDeactivated() && g_open_widget == widget) {
        history.end_light_edit(registry);
        g_open_widget = kNoWidget;
    }
}

bool draw_light_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history) {
    ecs::Light& light = registry.get<ecs::Light>(entity);
    bool changed = false;

    // The type is fixed at creation (ADR-0020 section 7).
    ImGui::TextDisabled("Type: %s", light.type == ecs::LightType::Point ? "Point" : "Directional");

    ecs::Light before = light;
    const bool color_edited = ImGui::ColorEdit3(
        "Color", light.color.data(), ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    if (color_edited) {
        clamp_light_values(light);
    }
    changed |= color_edited;
    track_light_widget(registry, entity, history, kLightColorWidget, before);
    // The swatch's picker popup edits the color through items the swatch widget does not
    // report as activated: open the interaction here so it is still one undo entry. It ends when
    // no item is active any more (draw_inspector_panel). A widget that is itself active or just
    // deactivated (a drag or typed value) was tracked above.
    if (color_edited && !history.light_edit_open() && !ImGui::IsItemActive() &&
        !ImGui::IsItemDeactivated()) {
        history.begin_light_edit(registry, entity, before);
        g_open_widget = kLightColorWidget;
    }

    before = light;
    const bool intensity_edited = ImGui::DragFloat("Intensity", &light.intensity, 0.05F, 0.0F,
                                                   1000.0F, "%.3f", ImGuiSliderFlags_AlwaysClamp);
    if (intensity_edited) {
        clamp_light_values(light);
    }
    changed |= intensity_edited;
    track_light_widget(registry, entity, history, kLightIntensityWidget, before);

    if (light.type == ecs::LightType::Point) {
        before = light;
        const bool range_edited =
            ImGui::DragFloat("Range", &light.range, 0.05F, kMinPointLightRange, 1000.0F, "%.2f m",
                             ImGuiSliderFlags_AlwaysClamp);
        if (range_edited) {
            clamp_light_values(light);
        }
        changed |= range_edited;
        track_light_widget(registry, entity, history, kLightRangeWidget, before);
    } else {
        before = light;
        changed |= ImGui::Checkbox("Cast Shadows", &light.cast_shadows);
        track_light_widget(registry, entity, history, kLightShadowWidget, before);
    }
    return changed;
}

// The name field's pending edit (see NameEditSession for the commit/discard rules).
NameEditSession g_name_edit;

void draw_name_field(ecs::Registry& registry, EditHistory& history, ecs::Entity selected,
                     std::uint64_t scene_epoch) {
    NameEditSession& edit = g_name_edit;
    edit.sync_idle_buffer(registry, selected, scene_epoch);

    // A distinct ImGui ID per entity (index + generation): when the selection changes
    // while the field is active, the old widget's deactivation must not be delivered to
    // the new entity's freshly loaded buffer (it would commit the old text to it).
    // reconcile() commits the abandoned edit to the entity it was typed for.
    const std::string hint = unnamed_entity_label(selected);
    ImGui::PushID(static_cast<int>(selected.index));
    ImGui::PushID(static_cast<int>(selected.generation));
    ImGui::InputTextWithHint("Name", hint.c_str(), edit.buffer(), edit.capacity());
    if (ImGui::IsItemActivated()) {
        edit.mark_editing();
    }
    edit.settle(registry, history, ImGui::IsItemActive());
    ImGui::PopID();
    ImGui::PopID();
}

} // namespace

const std::vector<ComponentInspectorEntry>& component_inspector_registry() {
    static const std::vector<ComponentInspectorEntry> registry = {
        ComponentInspectorEntry{
            .name = "Transform",
            .has = has_transform,
            .draw = draw_transform_inspector,
        },
        ComponentInspectorEntry{
            .name = "Light",
            .has = has_light,
            .draw = draw_light_inspector,
        },
    };
    return registry;
}

void draw_inspector_panel(scene::Scene& current_scene, ecs::Entity selected,
                          std::uint64_t scene_epoch, EditHistory& history) {
    // A widget that was active and then not submitted (the selection moved on mid-drag) never
    // reports its deactivation: close its interaction once nothing is active any more.
    if (g_open_widget != kNoWidget && !ImGui::IsAnyItemActive()) {
        history.end_transform_edit(current_scene.registry());
        history.end_light_edit(current_scene.registry());
        g_open_widget = kNoWidget;
    }
    g_name_edit.reconcile(current_scene.registry(), history, selected, scene_epoch);

    ImGui::Begin("Inspector");

    if (!current_scene.registry().valid(selected)) {
        ImGui::TextUnformatted("No entity selected.");
        ImGui::End();
        return;
    }

    ImGui::TextDisabled("Entity %u", selected.index);
    draw_name_field(current_scene.registry(), history, selected, scene_epoch);
    ImGui::Separator();

    for (const auto& entry : component_inspector_registry()) {
        if (entry.has(current_scene.registry(), selected)) {
            if (ImGui::CollapsingHeader(entry.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                entry.draw(current_scene.registry(), selected, history);
            }
        }
    }

    ImGui::End();
}

} // namespace aurore::editor
