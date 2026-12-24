#include "hierarchy_panel.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <imgui.h>
#include <string>
#include <vector>

#include "edit_history.hpp"
#include "entity_name.hpp"
#include "kit/icons.hpp"
#include "kit/widgets.hpp"
#include "selection_state.hpp"

namespace aurore::editor {

namespace {

// Drag-and-drop payload identifier (spec 0013 T005, R5) - carries the
// dragged entity's raw handle, not a pointer/index into anything that
// could dangle (ImGui itself copies the payload buffer verbatim).
constexpr const char* kEntityDragDropPayloadType = "AURORE_HIERARCHY_ENTITY";

void draw_entity_node(scene_io::Scene& current_scene, ecs::Entity entity, ecs::Entity& to_delete,
                      SelectionState& selection, EditHistory& history, ecs::Entity& frame_selected,
                      HierarchyActions& actions) {
    ecs::Registry& registry = current_scene.registry();

    ImGui::PushID(static_cast<int>(entity.index));

    const bool has_children = registry.has<world::Children>(entity) &&
                              !registry.get<world::Children>(entity).children.empty();

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                               ImGuiTreeNodeFlags_DefaultOpen;
    if (!has_children) {
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    }
    const bool selected = entity == frame_selected;
    if (selected) {
        flags |= ImGuiTreeNodeFlags_Selected;
        kit::begin_selected_row();
    }

    // Verbatim text via the format overload: a name containing "##"/"###" is shown
    // as typed instead of being parsed as an ImGui ID suffix. The enclosing PushID
    // keeps rows unique even when names repeat.
    const std::string label = entity_label(registry, entity);
    const bool node_open = ImGui::TreeNodeEx("entity", flags, "%s", label.c_str());
    if (selected) {
        kit::end_selected_row();
    }
    if (ImGui::IsItemClicked()) {
        selection.select(registry, entity);
        frame_selected = entity;
    }

    // Drag-and-drop reparenting (R5) - source: any node can be dragged.
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(kEntityDragDropPayloadType, &entity, sizeof(ecs::Entity));
        ImGui::TextUnformatted(label.c_str());
        ImGui::EndDragDropSource();
    }
    // Target: dropping onto a node reparents the dragged entity under it as one undoable
    // edit. The history refuses a drop onto the entity itself or onto one of its descendants
    // (it would build a Parent cycle, KI-0016): nothing changes and nothing is recorded.
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload =
                ImGui::AcceptDragDropPayload(kEntityDragDropPayloadType)) {
            const ecs::Entity dragged = *static_cast<const ecs::Entity*>(payload->Data);
            static_cast<void>(history.reparent(current_scene, dragged, entity));
        }
        ImGui::EndDragDropTarget();
    }

    if (ImGui::BeginPopupContextItem()) {
        kit::popup_background();
        if (ImGui::MenuItem("Create Child Entity")) {
            frame_selected = history.create(current_scene, selection, entity);
        }
        if (ImGui::MenuItem("Duplicate")) {
            const ecs::Entity copy = history.duplicate(current_scene, selection, entity);
            if (copy != ecs::kNullEntity) {
                frame_selected = copy;
            }
        }
        if (ImGui::MenuItem("Frame Selected")) {
            selection.select(registry, entity);
            frame_selected = entity;
            actions.frame_selected = true;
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
        const std::vector<ecs::Entity> children = registry.get<world::Children>(entity).children;
        for (ecs::Entity child : children) {
            draw_entity_node(current_scene, child, to_delete, selection, history, frame_selected,
                             actions);
        }
        ImGui::TreePop();
    }

    ImGui::PopID();
}

} // namespace

HierarchyActions draw_hierarchy_panel(scene_io::Scene& current_scene, SelectionState& selection,
                                      EditHistory& history) {
    HierarchyActions actions;
    ImGui::Begin("Hierarchy");

    ecs::Registry& registry = current_scene.registry();

    // The header buttons run the registry's commands (0041:T003): the editor runs the one
    // clicked after the panels, like a menu item, so the tree shows its result next frame.
    if (kit::button("##undo",
                    {.icon = kit::icon::kUndo, .tooltip = "Undo", .enabled = history.can_undo()})) {
        actions.command = MenuCommand::Undo;
    }
    ImGui::SameLine();
    if (kit::button("##redo",
                    {.icon = kit::icon::kRedo, .tooltip = "Redo", .enabled = history.can_redo()})) {
        actions.command = MenuCommand::Redo;
    }
    ImGui::SameLine();

    // Cache only this draw's validated value; SelectionState remains the authority.
    ecs::Entity frame_selected = selection.selected(registry);

    if (kit::button("Entity", {.icon = kit::icon::kAdd, .tooltip = "Create an entity"})) {
        actions.command = MenuCommand::CreateEmptyEntity;
    }
    // Lights are created like an entity: a child of the selection (or a root), one undoable
    // entry, selected on creation (ADR-0020 section 7).
    ImGui::SameLine();
    if (kit::button("##directional",
                    {.icon = kit::icon::kSun, .tooltip = "Create a directional light"})) {
        actions.command = MenuCommand::CreateDirectionalLight;
    }
    ImGui::SameLine();
    if (kit::button("##point", {.icon = kit::icon::kLight, .tooltip = "Create a point light"})) {
        actions.command = MenuCommand::CreatePointLight;
    }

    // Root entities: candidates are anything with a Transform (mirrors
    // world::propagate_world_transforms's identical root-finding
    // convention - the same entity set that can meaningfully appear in
    // a scene hierarchy today), filtered to those without a Parent. A
    // copy for the same reason as draw_entity_node's Children copies -
    // a root-level create/delete/drag this frame must not corrupt an
    // in-progress ecs::View iteration.
    std::vector<ecs::Entity> roots;
    for (auto [entity, transform] : ecs::View<world::Transform>(registry)) {
        (void)transform;
        if (!registry.has<world::Parent>(entity)) {
            roots.push_back(entity);
        }
    }

    ecs::Entity to_delete = ecs::kNullEntity;
    for (ecs::Entity root : roots) {
        draw_entity_node(current_scene, root, to_delete, selection, history, frame_selected,
                         actions);
    }

    // A blank area below the tree also accepts drops, to reparent an
    // entity back to being a root (drop anywhere not on another node).
    ImGui::Dummy(ImGui::GetContentRegionAvail());
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload =
                ImGui::AcceptDragDropPayload(kEntityDragDropPayloadType)) {
            const ecs::Entity dragged = *static_cast<const ecs::Entity*>(payload->Data);
            static_cast<void>(history.reparent(current_scene, dragged, ecs::kNullEntity));
        }
        ImGui::EndDragDropTarget();
    }

    if (to_delete != ecs::kNullEntity) {
        static_cast<void>(history.erase(current_scene, selection, to_delete));
    }

    ImGui::End();
    return actions;
}

} // namespace aurore::editor
