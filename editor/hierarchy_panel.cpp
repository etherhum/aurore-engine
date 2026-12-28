#include "hierarchy_panel.hpp"

#include <aurore/world/hierarchy_components.hpp>

#include <array>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "asset_browser.hpp"
#include "edit_history.hpp"
#include "entity_name.hpp"
#include "entity_ops.hpp"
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

// The row of a group that a plain press landed on: it can start a drag of the group, and only a
// release without one selects it alone.
ecs::Entity g_pressed_member = ecs::kNullEntity;

// What the rows must match (search_matches); empty: the tree shows.
std::array<char, 128> g_search{};

// What the rows of one draw share.
struct Tree {
    scene_io::Scene& scene;
    SelectionState& selection;
    EditHistory& history;
    ecs::Entity main; // at the start of the draw
    HierarchyActions actions;
    std::vector<ecs::Entity> rows; // the visible ones, in their order
    ecs::Entity clicked = ecs::kNullEntity;
};

// The whole selection when `entity` is in it, else itself.
std::vector<ecs::Entity> dragged_with(SelectionState& selection, const ecs::Registry& registry,
                                      ecs::Entity entity) {
    if (!selection.contains(entity)) {
        return {entity};
    }
    const std::span<const ecs::Entity> all = selection.all(registry);
    return {all.begin(), all.end()};
}

// `flat`: in the list of a search, without the rows below it.
void draw_entity_node(Tree& tree, ecs::Entity entity, bool flat = false) {
    ecs::Registry& registry = tree.scene.registry();

    const kit::Scope id = kit::ids(static_cast<int>(entity.index));

    const bool has_children = !flat && registry.has<world::Children>(entity) &&
                              !registry.get<world::Children>(entity).children.empty();

    const std::string label = entity_label(registry, entity);
    const kit::Scope children_open = kit::tree_row("entity", label,
                                                   {.selected = tree.selection.contains(entity),
                                                    .main = entity == tree.main,
                                                    .leaf = !has_children});
    tree.rows.push_back(entity);
    if (kit::item_clicked()) {
        tree.clicked = entity;
    }
    if (kit::item_deactivated() && std::exchange(g_pressed_member, ecs::kNullEntity) == entity) {
        tree.selection.select(registry, entity);
    }

    // Drag-and-drop reparenting (R5) - source: any node can be dragged.
    if (const kit::Scope source = kit::drag_source(kEntityDragDropPayloadType, entity)) {
        g_pressed_member = ecs::kNullEntity;
        const std::size_t count = dragged_with(tree.selection, registry, entity).size();
        kit::text(count > 1 ? std::format("{} entities", count) : label);
    }
    // Target: dropping onto a node reparents the dragged entity under it as one undoable
    // edit. The history refuses a drop onto the entity itself or onto one of its descendants
    // (it would build a Parent cycle, KI-0016): nothing changes and nothing is recorded.
    if (const kit::Scope target = kit::drop_target();
        target && kit::drop(kEntityDragDropPayloadType) == kit::Drop::Released) {
        if (const auto dragged = kit::dragged<ecs::Entity>(kEntityDragDropPayloadType)) {
            static_cast<void>(tree.history.reparent(
                tree.scene, dragged_with(tree.selection, registry, *dragged), entity));
        }
    }

    if (const kit::Scope menu = kit::context_menu()) {
        if (kit::menu_item("Create Child Entity")) {
            static_cast<void>(tree.history.create(tree.scene, tree.selection, entity));
        }
        const auto item = [](MenuCommand command) {
            const std::string shortcut = menu_shortcut(command);
            return kit::menu_item(menu_label(command), {.shortcut = shortcut.c_str()});
        };
        if (item(MenuCommand::FrameSelected)) {
            tree.selection.focus(registry, entity);
            tree.actions.frame_selected = true;
        }
        for (const MenuCommand command :
             {MenuCommand::Duplicate, MenuCommand::Rename, MenuCommand::Delete}) {
            if (item(command)) {
                tree.selection.focus(registry, entity);
                tree.actions.command = command;
            }
        }
    }

    if (children_open) {
        // A copy - deletion/reparenting below can mutate this entity's
        // own Children list mid-iteration (a child dragged onto a
        // sibling this same frame).
        const std::vector<ecs::Entity> children = registry.get<world::Children>(entity).children;
        for (ecs::Entity child : children) {
            draw_entity_node(tree, child);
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
    kit::same_line();
    if (kit::button("##spot", {.icon = kit::icon::kSpot, .tooltip = "Create a spot light"})) {
        actions.command = MenuCommand::CreateSpotLight;
    }

    const bool searching = g_search[0] != '\0';
    kit::next_width(searching ? -kit::line_height() * 2.0F : kit::available().x);
    kit::text_field("##search", g_search, "Search entities");
    if (searching) {
        kit::same_line();
        if (kit::button("##clear", {.icon = kit::icon::kClear, .tooltip = "Show all entities"})) {
            g_search.fill('\0');
        }
    }

    // The scene itself: with no entity selected the Inspector shows its settings.
    {
        const kit::Scope row = kit::tree_row(
            "scene", "Scene",
            {.selected = selection.selected(registry) == ecs::kNullEntity, .leaf = true});
        if (kit::item_clicked()) {
            selection.clear();
        }
        kit::tooltip("The environment, the sky, the exposure, the fog, the clouds and the wind");
    }
    kit::separator();

    Tree tree{.scene = current_scene,
              .selection = selection,
              .history = history,
              .main = selection.selected(registry),
              .actions = {},
              .rows = {}};
    // The entities are copied first: a create, delete or drag of this draw changes the components.
    if (searching) {
        for (const ecs::Entity entity : hierarchy_order(registry)) {
            if (registry.valid(entity) &&
                search_matches(entity_label(registry, entity), g_search.data())) {
                draw_entity_node(tree, entity, true);
            }
        }
        if (tree.rows.empty()) {
            kit::text_muted("No entity matches.");
        }
    } else {
        for (const ecs::Entity root : root_entities(registry)) {
            draw_entity_node(tree, root);
        }
    }
    if (tree.actions.command) {
        actions.command = tree.actions.command;
    }
    actions.frame_selected = tree.actions.frame_selected;
    // After the last row, because a range may end below the row clicked.
    if (tree.clicked != ecs::kNullEntity) {
        const kit::Modifiers keys = kit::modifiers();
        g_pressed_member = ecs::kNullEntity;
        if (keys.shift) {
            selection.select_range(registry, tree.rows, tree.clicked, keys.command);
        } else if (keys.command) {
            selection.toggle(registry, tree.clicked);
        } else {
            if (selection.contains(tree.clicked)) {
                g_pressed_member = tree.clicked;
            }
            selection.focus(registry, tree.clicked); // alone, unless it is in the group
        }
    }

    // A blank area below the tree also accepts drops, to reparent an
    // entity back to being a root (drop anywhere not on another node).
    kit::space(kit::available());
    if (const kit::Scope target = kit::drop_target();
        target && kit::drop(kEntityDragDropPayloadType) == kit::Drop::Released) {
        if (const auto dragged = kit::dragged<ecs::Entity>(kEntityDragDropPayloadType)) {
            static_cast<void>(history.reparent(
                current_scene, dragged_with(selection, registry, *dragged), ecs::kNullEntity));
        }
    }

    return actions;
}

} // namespace aurore::editor
