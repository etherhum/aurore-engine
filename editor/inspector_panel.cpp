#define GLM_ENABLE_EXPERIMENTAL
#include "inspector_panel.hpp"

#include <aurore/ecs/components.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>
#include <imgui.h>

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
bool draw_transform_inspector(ecs::Registry& registry, ecs::Entity entity) {
    ecs::Transform& transform = registry.get<ecs::Transform>(entity);
    bool changed = false;

    changed |= ImGui::DragFloat3("Position", &transform.position.x, 0.05F);

    glm::vec3 euler_degrees = glm::degrees(glm::eulerAngles(transform.rotation));
    if (ImGui::DragFloat3("Rotation", &euler_degrees.x, 1.0F)) {
        transform.rotation = glm::quat(glm::radians(euler_degrees));
        changed = true;
    }

    changed |= ImGui::DragFloat3("Scale", &transform.scale.x, 0.05F, 0.0001F);

    return changed;
}

} // namespace

const std::vector<ComponentInspectorEntry>& component_inspector_registry() {
    static const std::vector<ComponentInspectorEntry> registry = {
        ComponentInspectorEntry{
            .name = "Transform",
            .has = has_transform,
            .draw = draw_transform_inspector,
        },
    };
    return registry;
}

void draw_inspector_panel(scene::Scene& current_scene, ecs::Entity selected) {
    ImGui::Begin("Inspector");

    if (!current_scene.registry().valid(selected)) {
        ImGui::TextUnformatted("No entity selected.");
        ImGui::End();
        return;
    }

    ImGui::Text("Entity %u", selected.index);
    ImGui::Separator();

    for (const auto& entry : component_inspector_registry()) {
        if (entry.has(current_scene.registry(), selected)) {
            if (ImGui::CollapsingHeader(entry.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
                entry.draw(current_scene.registry(), selected);
            }
        }
    }

    ImGui::End();
}

} // namespace aurore::editor
