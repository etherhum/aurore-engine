#include "inspector_panel.hpp"

#include <aurore/ecs/name.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "animator_authoring.hpp"
#include "camera_authoring.hpp"
#include "edit_history.hpp"
#include "entity_name.hpp"
#include "environment_panel.hpp"
#include "inspector_fields.hpp"
#include "inspector_sections.hpp"
#include "kit/input.hpp"
#include "kit/menus.hpp"
#include "kit/widgets.hpp"
#include "physics_authoring.hpp"
#include "sky_panel.hpp"
#include "terrain_authoring.hpp"
#include "vegetation_authoring.hpp"

namespace aurore::editor {

namespace {

// At the right of the fields: the longest labels fit.
constexpr float kLabelRoom = 170.0F;

template <typename Component>
bool has_component(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<Component>(entity);
}

// The "Add Component" menu (ADR-0025 section 7, ADR-0028 section 4, ADR-0029 section 1, ADR-0035
// section 4, ADR-0037 section 7, ADR-0057): Rigid Body, Collider > Box/Sphere, Character
// Controller, Animator, Camera, Terrain and Vegetation, each offered only while one of `entities`
// does not have it (Terrain and Vegetation also only while the scene has none and outside Play, and
// to the last entity only).
void draw_add_component_menu(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                             EditHistory& history, MaterialInspectorContext& context) {
    const ecs::Entity entity = entities.back();
    if (kit::button("Add Component")) {
        kit::open_popup("AddComponent");
    }
    const kit::Scope popup = kit::popup("AddComponent");
    if (!popup) {
        return;
    }
    const auto lacks = [&]<typename Component>(std::type_identity<Component>) {
        return std::ranges::any_of(
            entities, [&](ecs::Entity each) { return !registry.has<Component>(each); });
    };
    // Those that have it already are left as they are.
    const auto add = [&](auto action) {
        const EditHistory::Group step(history);
        for (const ecs::Entity each : entities) {
            static_cast<void>(action(each));
        }
    };
    if (kit::menu_item("Rigid Body", {.enabled = lacks(std::type_identity<world::RigidBody>{})})) {
        add([&](ecs::Entity each) { return add_rigid_body(registry, history, each); });
    }
    if (const kit::Scope menu =
            kit::menu("Collider", lacks(std::type_identity<world::Collider>{}))) {
        const auto offer = [&](const char* name, ColliderShapeKind kind) {
            if (kit::menu_item(name)) {
                add([&](ecs::Entity each) {
                    return add_collider(registry, context.assets, history, each, kind);
                });
            }
        };
        offer("Box", ColliderShapeKind::Box);
        offer("Sphere", ColliderShapeKind::Sphere);
    }
    if (kit::menu_item("Character Controller",
                       {.enabled = lacks(std::type_identity<world::CharacterController>{})})) {
        add([&](ecs::Entity each) { return add_character_controller(registry, history, each); });
    }
    if (kit::menu_item("Animator", {.enabled = lacks(std::type_identity<world::Animator>{})})) {
        add([&](ecs::Entity each) { return add_animator(registry, history, each); });
    }
    if (kit::menu_item("Camera", {.enabled = lacks(std::type_identity<world::Camera>{})})) {
        add([&](ecs::Entity each) { return add_camera(registry, history, each); });
    }
    if (kit::menu_item("Terrain", {.enabled = !world::choose_terrain(registry).found &&
                                              !context.terrain_refusal.has_value()})) {
        const std::uint64_t pushes = history.pushes();
        const TerrainAuthoringResult result = add_terrain(registry, history, entity);
        log_terrain_result(result);
        context.report_terrain(result.ok, result.message);
        if (result.ok) {
            static_cast<void>(resnap_plants(registry, history, pushes));
        }
    }
    if (kit::menu_item("Vegetation", {.enabled = !world::choose_vegetation(registry).found &&
                                                 !context.vegetation_refusal.has_value()})) {
        const VegetationAuthoringResult result = add_vegetation(registry, history, entity);
        log_vegetation_result(result);
        context.report_vegetation(result.ok, result.message);
    }
}

// The name field's pending edit (see NameEditSession for the commit/discard rules).
NameEditSession g_name_edit;
bool g_name_requested = false; // edit_entity_name(), until the field is drawn

void draw_name_field(ecs::Registry& registry, EditHistory& history, ecs::Entity selected,
                     std::uint64_t scene_epoch) {
    NameEditSession& edit = g_name_edit;
    edit.sync_idle_buffer(registry, selected, scene_epoch);

    // A distinct identity per entity (index + generation): when the selection changes
    // while the field is active, the old widget's deactivation must not be delivered to
    // the new entity's freshly loaded buffer (it would commit the old text to it).
    // reconcile() commits the abandoned edit to the entity it was typed for.
    const std::string hint = unnamed_entity_label(selected);
    const kit::Scope id = kit::ids(static_cast<int>(selected.index));
    const kit::Scope reuse = kit::ids(static_cast<int>(selected.generation));
    if (std::exchange(g_name_requested, false)) {
        kit::focus_next();
    }
    kit::text_field("Name", {edit.buffer(), edit.capacity()}, hint.c_str());
    if (kit::item_activated()) {
        edit.mark_editing();
    }
    edit.settle(registry, history, kit::item_active());
}

} // namespace

const std::vector<ComponentInspectorEntry>& component_inspector_registry() {
    static const std::vector<ComponentInspectorEntry> registry = {
        ComponentInspectorEntry{
            .name = "Transform",
            .has = has_component<world::Transform>,
            .draw = draw_transform_inspector,
        },
        ComponentInspectorEntry{
            .name = "Light",
            .has = has_component<world::Light>,
            .draw = draw_light_inspector,
        },
        ComponentInspectorEntry{
            .name = "Material",
            .has = has_component<world::MeshRenderer>,
            .draw = draw_material_inspector,
        },
        ComponentInspectorEntry{
            .name = "Rigid Body",
            .has = has_component<world::RigidBody>,
            .draw = draw_rigid_body_inspector,
        },
        ComponentInspectorEntry{
            .name = "Collider",
            .has = has_component<world::Collider>,
            .draw = draw_collider_inspector,
        },
        ComponentInspectorEntry{
            .name = "Character Controller",
            .has = has_component<world::CharacterController>,
            .draw = draw_character_controller_inspector,
        },
        ComponentInspectorEntry{
            .name = "Animator",
            .has = has_component<world::Animator>,
            .draw = draw_animator_inspector,
        },
        ComponentInspectorEntry{
            .name = "Camera",
            .has = has_component<world::Camera>,
            .draw = draw_camera_inspector,
        },
        ComponentInspectorEntry{
            .name = "Terrain",
            .has = has_component<world::Terrain>,
            .draw = draw_terrain_inspector,
        },
        ComponentInspectorEntry{
            .name = "Vegetation",
            .has = has_component<world::Vegetation>,
            .draw = draw_vegetation_inspector,
        },
    };
    return registry;
}

void edit_entity_name() {
    g_name_requested = true;
}

void draw_inspector_panel(scene_io::Scene& current_scene, std::span<const ecs::Entity> group,
                          std::uint64_t scene_epoch, EditHistory& history,
                          MaterialInspectorContext& materials,
                          const SceneSettingsContext& settings) {
    const ecs::Entity selected = group.empty() ? ecs::kNullEntity : group.back();
    if (take_abandoned_edit()) {
        ecs::Registry& registry = current_scene.registry();
        const bool terrain = history.edit_open<world::Terrain>();
        const std::uint64_t pushes = history.pushes();
        history.finish_interactions(registry);
        if (terrain) {
            static_cast<void>(resnap_plants(registry, history, pushes));
        }
    }
    g_name_edit.reconcile(current_scene.registry(), history, selected, scene_epoch);

    if (g_name_requested) {
        kit::focus_window(kInspectorWindow);
    }
    const kit::Scope window = kit::window(kInspectorWindow);

    if (!current_scene.registry().valid(selected)) {
        g_name_requested = false;
        if (window) {
            kit::text_muted("Scene settings");
            const kit::Scope fields = kit::label_room(kLabelRoom);
            draw_environment_section(current_scene, history, settings.catalog,
                                     settings.environment);
            draw_sky_section(current_scene, history);
            draw_time_section(current_scene, history, settings.clock);
            draw_weather_section(current_scene, history);
            draw_fog_section(current_scene, history);
            draw_clouds_section(current_scene, history);
            draw_particles_section(current_scene, history);
            draw_wind_section(current_scene, history);
        }
        return;
    }
    if (!window) {
        g_name_edit.settle(current_scene.registry(), history, false); // the field let go
        return;
    }

    const kit::Scope fields = kit::label_room(kLabelRoom);
    kit::text_muted(group.size() > 1
                        ? std::to_string(group.size()) + " entities; the name is the last one's"
                        : "Entity " + std::to_string(selected.index));
    draw_name_field(current_scene.registry(), history, selected, scene_epoch);
    kit::separator();

    for (const auto& entry : component_inspector_registry()) {
        if (entry.has(current_scene.registry(), selected)) {
            if (kit::section(entry.name.c_str())) {
                // One ID scope per section: widgets of different sections may share a label
                // (the collider's and the character's "Radius (m)").
                const kit::Scope id = kit::ids(entry.name.c_str());
                std::vector<ecs::Entity> with;
                std::ranges::copy_if(group, std::back_inserter(with), [&](ecs::Entity entity) {
                    return entry.has(current_scene.registry(), entity);
                });
                entry.draw(current_scene.registry(), with, history, materials);
            }
        }
    }

    draw_animation_section(current_scene.registry(), group, materials);

    kit::separator();
    draw_add_component_menu(current_scene.registry(), group, history, materials);
}

} // namespace aurore::editor
