#include "hierarchy_panel.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <string>
#include <vector>

#include "edit_history.hpp"
#include "entity_name.hpp"
#include "keymap.hpp"
#include "kit/drag_drop.hpp"
#include "kit/icons.hpp"
#include "kit/input.hpp"
#include "kit/menus.hpp"
#include "kit/widgets.hpp"
#include "selection_state.hpp"

namespace aurore::editor {

namespace {

// Drag-and-drop payload identifier (spec 0013 T005, R5) - carries the
// dragged entity's raw handle, not a pointer/index into anything that
// could dangle (the interface keeps a copy).
constexpr const char* kEntityDragDropPayloadType = "AURORE_HIERARCHY_ENTITY";

void draw_entity_node(scene_io::Scene& current_scene, ecs::Entity entity, SelectionState& selection,
                      EditHistory& history, ecs::Entity& frame_selected,
                      HierarchyActions& actions) {
    ecs::Registry& registry = current_scene.registry();

    const kit::Scope id = kit::ids(static_cast<int>(entity.index));

    const bool has_children = registry.has<world::Children>(entity) &&
                              !registry.get<world::Children>(entity).children.empty();

    const std::string label = entity_label(registry, entity);
    const kit::Scope children_open = kit::tree_row(
        "entity", label, {.selected = entity == frame_selected, .leaf = !has_children});
    if (kit::item_clicked()) {
        selection.select(registry, entity);
        frame_selected = entity;
    }

    // Drag-and-drop reparenting (R5) - source: any node can be dragged.
    if (const kit::Scope source = kit::drag_source(kEntityDragDropPayloadType, entity)) {
        kit::text(label);
    }
    // Target: dropping onto a node reparents the dragged entity under it as one undoable
    // edit. The history refuses a drop onto the entity itself or onto one of its descendants
    // (it would build a Parent cycle, KI-0016): nothing changes and nothing is recorded.
    if (const kit::Scope target = kit::drop_target();
        target && kit::drop(kEntityDragDropPayloadType) == kit::Drop::Released) {
        if (const auto dragged = kit::dragged<ecs::Entity>(kEntityDragDropPayloadType)) {
            static_cast<void>(history.reparent(current_scene, *dragged, entity));
        }
    }

    if (const kit::Scope menu = kit::context_menu()) {
        if (kit::menu_item("Create Child Entity")) {
            frame_selected = history.create(current_scene, selection, entity);
        }
        const auto item = [](MenuCommand command) {
            const std::string shortcut = menu_shortcut(command);
            return kit::menu_item(menu_label(command), {.shortcut = shortcut.c_str()});
        };
        if (item(MenuCommand::Duplicate)) {
            const ecs::Entity copy = history.duplicate(current_scene, selection, entity);
            if (copy != ecs::kNullEntity) {
                frame_selected = copy;
            }
        }
        if (item(MenuCommand::FrameSelected)) {
            selection.select(registry, entity);
            frame_selected = entity;
            actions.frame_selected = true;
        }
        for (const MenuCommand command : {MenuCommand::Rename, MenuCommand::Delete}) {
            if (item(command)) {
                selection.select(registry, entity);
                frame_selected = entity;
                actions.command = command;
            }
        }
    }

    if (children_open) {
        // A copy - deletion/reparenting below can mutate this entity's
        // own Children list mid-iteration (a child dragged onto a
        // sibling this same frame).
        const std::vector<ecs::Entity> children = registry.get<world::Children>(entity).children;
        for (ecs::Entity child : children) {
            draw_entity_node(current_scene, child, selection, history, frame_selected, actions);
        }
    }
}

} // namespace

HierarchyActions draw_hierarchy_panel(scene_io::Scene& current_scene, SelectionState& selection,
                                      EditHistory& history) {
    HierarchyActions actions;
    const kit::Scope window = kit::window(kHierarchyWindow);
    if (!window) {
        return actions;
    }

    ecs::Registry& registry = current_scene.registry();

    // The header buttons run the registry's commands (0041:T003): the editor runs the one
    // clicked after the panels, like a menu item, so the tree shows its result next frame.
    const std::string undo = with_shortcut("Undo", MenuCommand::Undo);
    if (kit::button(
            "##undo",
            {.icon = kit::icon::kUndo, .tooltip = undo.c_str(), .enabled = history.can_undo()})) {
        actions.command = MenuCommand::Undo;
    }
    kit::same_line();
    const std::string redo = with_shortcut("Redo", MenuCommand::Redo);
    if (kit::button(
            "##redo",
            {.icon = kit::icon::kRedo, .tooltip = redo.c_str(), .enabled = history.can_redo()})) {
        actions.command = MenuCommand::Redo;
    }
    kit::same_line();

    // Cache only this draw's validated value; SelectionState remains the authority.
    ecs::Entity frame_selected = selection.selected(registry);

    if (kit::button("Entity", {.icon = kit::icon::kAdd, .tooltip = "Create an entity"})) {
        actions.command = MenuCommand::CreateEmptyEntity;
    }
    // Lights are created like an entity: a child of the selection (or a root), one undoable
    // entry, selected on creation (ADR-0020 section 7).
    kit::same_line();
    if (kit::button("##directional",
                    {.icon = kit::icon::kSun, .tooltip = "Create a directional light"})) {
        actions.command = MenuCommand::CreateDirectionalLight;
    }
    kit::same_line();
    if (kit::button("##point", {.icon = kit::icon::kLight, .tooltip = "Create a point light"})) {
        actions.command = MenuCommand::CreatePointLight;
    }

    // The scene itself: with no entity selected the Inspector shows its settings.
    {
        const kit::Scope row = kit::tree_row(
            "scene", "Scene", {.selected = frame_selected == ecs::kNullEntity, .leaf = true});
        if (kit::item_clicked()) {
            selection.clear();
            frame_selected = ecs::kNullEntity;
        }
        kit::tooltip("The environment, the sky, the exposure, the fog and the wind");
    }
    kit::separator();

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

    for (ecs::Entity root : roots) {
        draw_entity_node(current_scene, root, selection, history, frame_selected, actions);
    }

    // A blank area below the tree also accepts drops, to reparent an
    // entity back to being a root (drop anywhere not on another node).
    kit::space(kit::available());
    if (const kit::Scope target = kit::drop_target();
        target && kit::drop(kEntityDragDropPayloadType) == kit::Drop::Released) {
        if (const auto dragged = kit::dragged<ecs::Entity>(kEntityDragDropPayloadType)) {
            static_cast<void>(history.reparent(current_scene, *dragged, ecs::kNullEntity));
        }
    }

    return actions;
}

} // namespace aurore::editor
