#include "hierarchy_panel.hpp"

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/hierarchy_components.hpp>

#include <cstdio>
#include <imgui.h>
#include <vector>

#include "selection_state.hpp"

namespace aurore::editor {

namespace {

// Drag-and-drop payload identifier (spec 0013 T005, R5) - carries the
// dragged entity's raw handle, not a pointer/index into anything that
// could dangle (ImGui itself copies the payload buffer verbatim).
constexpr const char* kEntityDragDropPayloadType = "AURORE_HIERARCHY_ENTITY";

// Entity-deletion child-reparenting algorithm (spec 0013 T005 R4,
// plan.md's "Entity-deletion child-reparenting algorithm" verbatim):
// a deleted entity's children are reparented to its own parent (or
// become roots if it had none), never silently orphaned or destroyed
// alongside it - matches every researched editor's (Unity/Unreal/
// Godot) default single-entity-delete behavior (research.md).
void delete_entity(scene::Scene& current_scene, ecs::Entity entity, SelectionState& selection) {
    ecs::Registry& registry = current_scene.registry();
    if (!registry.valid(entity)) {
        return;
    }

    const bool is_selected = selection.selected(registry) == entity;

    const ecs::Entity grandparent = registry.has<scene::Parent>(entity)
                                        ? registry.get<scene::Parent>(entity).parent
                                        : ecs::kNullEntity;

    if (registry.has<scene::Children>(entity)) {
        // A copy, not a live reference - set_parent/clear_parent below
        // mutate the same Children list mid-iteration otherwise (both
        // this entity's own list via reparenting away, and the new
        // parent's list via appending).
        const std::vector<ecs::Entity> children = registry.get<scene::Children>(entity).children;
        for (ecs::Entity child : children) {
            if (grandparent != ecs::kNullEntity && registry.valid(grandparent)) {
                current_scene.set_parent(child, grandparent);
            } else {
                current_scene.clear_parent(child); // child becomes a root.
            }
        }
    }

    current_scene.clear_parent(entity); // detach from its own parent's Children first.
    registry.destroy(entity);

    if (is_selected) {
        selection.clear();
    }
}

void draw_entity_node(scene::Scene& current_scene, ecs::Entity entity, ecs::Entity& to_delete,
                      SelectionState& selection, ecs::Entity& frame_selected) {
    ecs::Registry& registry = current_scene.registry();

    ImGui::PushID(static_cast<int>(entity.index));

    const bool has_children = registry.has<scene::Children>(entity) &&
                              !registry.get<scene::Children>(entity).children.empty();

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_DefaultOpen;
    if (!has_children) {
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }
    if (entity == frame_selected) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    char label[32];
    std::snprintf(label, sizeof(label), "Entity %u", entity.index);

    const bool node_open = ImGui::TreeNodeEx(label, flags);
    if (ImGui::IsItemClicked()) {
        selection.select(registry, entity);
        frame_selected = entity;
    }

    // Drag-and-drop reparenting (R5) - source: any node can be dragged.
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(kEntityDragDropPayloadType, &entity, sizeof(ecs::Entity));
        ImGui::Text("Entity %u", entity.index);
        ImGui::EndDragDropSource();
    }
    // Target: dropping onto a node reparents the dragged entity under
    // it. Scene::set_parent() itself has no cycle-detection guard (M11
    // - not this milestone's concern to add, R6 forbids new
    // engine/scene public API); dropping an ancestor onto its own
    // descendant would corrupt the hierarchy, so guard against dropping
    // onto self here as the one cheap, obviously-wrong case.
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload =
                ImGui::AcceptDragDropPayload(kEntityDragDropPayloadType)) {
            const ecs::Entity dragged = *static_cast<const ecs::Entity*>(payload->Data);
            if (dragged != entity && registry.valid(dragged)) {
                current_scene.set_parent(dragged, entity);
            }
        }
        ImGui::EndDragDropTarget();
    }

    if (ImGui::BeginPopupContextItem()) {
        if (ImGui::MenuItem("Create Child Entity")) {
            const ecs::Entity created = registry.create();
            registry.emplace<ecs::Transform>(created);
            current_scene.set_parent(created, entity);
            selection.select(registry, created);
            frame_selected = created;
        }
        if (ImGui::MenuItem("Delete")) {
            to_delete = entity;
        }
        ImGui::EndPopup();
    }

    if (has_children && node_open) {
        // A copy - deletion/reparenting below can mutate this entity's
        // own Children list mid-iteration (a child dragged onto a
        // sibling, or deleted via its own context menu this same
        // frame).
        const std::vector<ecs::Entity> children = registry.get<scene::Children>(entity).children;
        for (ecs::Entity child : children) {
            draw_entity_node(current_scene, child, to_delete, selection, frame_selected);
        }
        ImGui::TreePop();
    }

    ImGui::PopID();
}

} // namespace

void draw_hierarchy_panel(scene::Scene& current_scene, SelectionState& selection) {
    ImGui::Begin("Hierarchy");

    ecs::Registry& registry = current_scene.registry();
    // Cache only this draw's validated value; SelectionState remains the authority.
    ecs::Entity frame_selected = selection.selected(registry);

    if (ImGui::Button("Create Entity")) {
        const ecs::Entity created = registry.create();
        registry.emplace<ecs::Transform>(created);
        if (frame_selected != ecs::kNullEntity) {
            current_scene.set_parent(created, frame_selected);
        }
        selection.select(registry, created);
        frame_selected = created;
    }

    // Root entities: candidates are anything with a Transform (mirrors
    // scene::propagate_world_transforms's identical root-finding
    // convention - the same entity set that can meaningfully appear in
    // a scene hierarchy today), filtered to those without a Parent. A
    // copy for the same reason as draw_entity_node's Children copies -
    // a root-level create/delete/drag this frame must not corrupt an
    // in-progress ecs::View iteration.
    std::vector<ecs::Entity> roots;
    for (auto [entity, transform] : ecs::View<ecs::Transform>(registry)) {
        (void)transform;
        if (!registry.has<scene::Parent>(entity)) {
            roots.push_back(entity);
        }
    }

    ecs::Entity to_delete = ecs::kNullEntity;
    for (ecs::Entity root : roots) {
        draw_entity_node(current_scene, root, to_delete, selection, frame_selected);
    }

    // A blank area below the tree also accepts drops, to reparent an
    // entity back to being a root (drop anywhere not on another node).
    ImGui::Dummy(ImGui::GetContentRegionAvail());
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload =
                ImGui::AcceptDragDropPayload(kEntityDragDropPayloadType)) {
            const ecs::Entity dragged = *static_cast<const ecs::Entity*>(payload->Data);
            if (registry.valid(dragged)) {
                current_scene.clear_parent(dragged);
            }
        }
        ImGui::EndDragDropTarget();
    }

    if (to_delete != ecs::kNullEntity) {
        delete_entity(current_scene, to_delete, selection);
    }

    ImGui::End();
}

} // namespace aurore::editor
