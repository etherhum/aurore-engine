#include <aurore/world/components.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include "camera_authoring.hpp"
#include "edit_history.hpp"
#include "inspector_fields.hpp"
#include "inspector_panel.hpp"
#include "inspector_sections.hpp"
#include "kit/widgets.hpp"
#include "physics_authoring.hpp"

namespace aurore::editor {

namespace {

constexpr float kColliderDragSpeed = 0.01F;

// Why Play does not use a component as it is; nothing when it does.
template <typename Text> void draw_warning(const std::optional<Text>& message) {
    if (message.has_value()) {
        kit::paragraph(*message, kit::style().warning);
    }
}

} // namespace

bool draw_transform_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                              MaterialInspectorContext& /*context*/) {
    return draw_component_fields<world::Transform>(registry, entity, history);
}

bool draw_light_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                          MaterialInspectorContext& /*context*/) {
    return draw_component_fields<world::Light>(registry, entity, history);
}

bool draw_rigid_body_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                               MaterialInspectorContext& /*context*/) {
    draw_warning(physics_status_message(registry, entity));
    bool changed = draw_component_fields<world::RigidBody>(registry, entity, history);
    if (kit::button("Remove Rigid Body")) {
        changed |= remove_rigid_body(registry, history, entity);
    }
    return changed;
}

bool draw_collider_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                             MaterialInspectorContext& context) {
    draw_warning(physics_status_message(registry, entity));
    bool changed = false;

    const auto track = [&](const char* label, const PhysicsState& before, bool edited) {
        if (edited) {
            clamp_collider(registry.get<world::Collider>(entity));
        }
        const WidgetEdit edit = last_widget_edit(label, edited);
        if (edit.begins) {
            history.begin_edit<PhysicsState>(registry, entity, before);
        }
        if (edit.ends) {
            history.end_edit<PhysicsState>(registry);
        }
        changed |= edited;
    };

    const ColliderShapeKind kind = collider_shape_kind(registry.get<world::Collider>(entity));
    if (const kit::Scope list =
            kit::combo("Shape", kind == ColliderShapeKind::Box ? "Box" : "Sphere")) {
        if (kit::option("Box", kind == ColliderShapeKind::Box)) {
            changed |= set_collider_shape(registry, history, entity, ColliderShapeKind::Box);
        }
        if (kit::option("Sphere", kind == ColliderShapeKind::Sphere)) {
            changed |= set_collider_shape(registry, history, entity, ColliderShapeKind::Sphere);
        }
    }

    // Fetched after the shape selector, which may have replaced the shape alternative.
    world::Collider& collider = registry.get<world::Collider>(entity);
    const PhysicsState before = capture_physics(registry, entity);
    track("Center (m)", before,
          kit::drag3("Center (m)", xyz(collider.center),
                     {.speed = kColliderDragSpeed,
                      .limits = kit::Limits{-kMaxColliderCenter, kMaxColliderCenter}}));

    const PhysicsState centered = capture_physics(registry, entity);
    const kit::NumberOptions size{.speed = kColliderDragSpeed,
                                  .limits = kit::Limits{kMinColliderSize, kMaxColliderSize}};
    if (auto* box = std::get_if<physics::BoxShape>(&collider.shape)) {
        track("Half Extents (m)", centered,
              kit::drag3("Half Extents (m)", xyz(box->half_extents), size));
    } else if (auto* sphere = std::get_if<physics::SphereShape>(&collider.shape)) {
        track("Radius (m)", centered, kit::drag("Radius (m)", sphere->radius, size));
    }

    if (registry.has<world::MeshRenderer>(entity)) {
        if (kit::button("Fit to Mesh")) {
            changed |= fit_collider_to_mesh(registry, context.assets, history, entity);
        }
        kit::same_line();
    }
    if (kit::button("Remove Collider")) {
        changed |= remove_collider(registry, history, entity);
    }
    return changed;
}

bool draw_character_controller_inspector(ecs::Registry& registry, ecs::Entity entity,
                                         EditHistory& history,
                                         MaterialInspectorContext& /*context*/) {
    draw_warning(character_status_message(registry, entity));
    bool changed = draw_component_fields<world::CharacterController>(registry, entity, history);
    if (kit::button("Remove Character Controller")) {
        changed |= remove_character_controller(registry, history, entity);
    }
    return changed;
}

bool draw_camera_inspector(ecs::Registry& registry, ecs::Entity entity, EditHistory& history,
                           MaterialInspectorContext& /*context*/) {
    draw_warning(camera_status_message(registry, entity));
    kit::hint("Play follows the character with it; its Transform is not used.");
    bool changed = draw_component_fields<world::Camera>(registry, entity, history);
    if (kit::button("Remove Camera")) {
        changed |= remove_camera(registry, history, entity);
    }
    return changed;
}

} // namespace aurore::editor
