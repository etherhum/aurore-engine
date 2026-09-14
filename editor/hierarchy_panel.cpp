#include "hierarchy_panel.hpp"

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/hierarchy_components.hpp>

#include <cstdio>
#include <imgui.h>

namespace aurore::editor {

namespace {

// Persists the currently-selected entity across frames (selection-only,
// spec.md's "Open questions" recommendation - no editing). A single
// static is sufficient for this milestone's single-window, single-Scene
// editor; revisit if/when Phase 11b needs to share selection state with
// an inspector panel.
ecs::Entity g_selected_entity = ecs::kNullEntity;

void draw_entity_node(ecs::Registry& registry, ecs::Entity entity) {
    ImGui::PushID(static_cast<int>(entity.index));

    const bool has_children = registry.has<scene::Children>(entity) &&
                              !registry.get<scene::Children>(entity).children.empty();

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_DefaultOpen;
    if (!has_children) {
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }
    if (entity == g_selected_entity) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    char label[32];
    std::snprintf(label, sizeof(label), "Entity %u", entity.index);

    const bool node_open = ImGui::TreeNodeEx(label, flags);
    if (ImGui::IsItemClicked()) {
        g_selected_entity = entity;
    }

    if (has_children && node_open) {
        for (ecs::Entity child : registry.get<scene::Children>(entity).children) {
            draw_entity_node(registry, child);
        }
        ImGui::TreePop();
    }

    ImGui::PopID();
}

} // namespace

void draw_hierarchy_panel(scene::Scene& current_scene) {
    ImGui::Begin("Hierarchy");

    ecs::Registry& registry = current_scene.registry();

    // Root entities: candidates are anything with a Transform (mirrors
    // scene::propagate_world_transforms's identical root-finding
    // convention - the same entity set that can meaningfully appear in
    // a scene hierarchy today), filtered to those without a Parent.
    for (auto [entity, transform] : ecs::View<ecs::Transform>(registry)) {
        (void)transform;
        if (!registry.has<scene::Parent>(entity)) {
            draw_entity_node(registry, entity);
        }
    }

    ImGui::End();
}

} // namespace aurore::editor
