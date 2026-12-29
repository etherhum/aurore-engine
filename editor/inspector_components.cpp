#include <aurore/world/components.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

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

template <typename Owner> using RotationMember = glm::quat Owner::*;

// Leaves the rotation of the sun to the time of day.
struct TransformTarget : ComponentTarget<world::Transform> {
    bool sun = false;

    [[nodiscard]] bool locked(const world::Field<world::Transform>& field) const {
        return sun && std::holds_alternative<RotationMember<world::Transform>>(field.member);
    }
};

// Does `action` to each entity as one step. Returns whether one of them changed.
template <typename Action>
bool for_each(EditHistory& history, std::span<const ecs::Entity> entities, Action action) {
    const EditHistory::Group step(history);
    bool changed = false;
    for (const ecs::Entity entity : entities) {
        changed |= action(entity);
    }
    return changed;
}

} // namespace

bool draw_transform_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                              EditHistory& history, MaterialInspectorContext& context) {
    const bool sun = std::ranges::contains(entities, context.clock_sun);
    const bool changed =
        draw_fields<world::Transform>(TransformTarget{{registry, entities, history}, sun});
    if (sun) {
        kit::hint("The time of day turns the sun.");
    }
    return changed;
}

bool draw_light_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                          EditHistory& history, MaterialInspectorContext& /*context*/) {
    return draw_component_fields<world::Light>(registry, entities, history);
}

bool draw_rigid_body_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                               EditHistory& history, MaterialInspectorContext& /*context*/) {
    draw_warning(physics_status_message(registry, entities.back()));
    bool changed = draw_component_fields<world::RigidBody>(registry, entities, history);
    if (kit::button("Remove Rigid Body")) {
        changed |= for_each(history, entities, [&](ecs::Entity entity) {
            return remove_rigid_body(registry, history, entity);
        });
    }
    return changed;
}

bool draw_collider_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                             EditHistory& history, MaterialInspectorContext& context) {
    draw_warning(physics_status_message(registry, entities.back()));
    const auto each = [&](auto action) { return for_each(history, entities, action); };
    bool changed = false;

    const auto shown = [&]() -> const world::Collider& {
        return registry.get<world::Collider>(entities.back());
    };
    const ColliderShapeKind kind = collider_shape_kind(shown());
    const bool mixed_kind = std::ranges::any_of(entities, [&](ecs::Entity entity) {
        return collider_shape_kind(registry.get<world::Collider>(entity)) != kind;
    });
    const char* const kind_name = kind == ColliderShapeKind::Box ? "Box" : "Sphere";
    if (const kit::Scope list = kit::combo("Shape", mixed_kind ? kit::kMixed : kind_name)) {
        const auto offer = [&](const char* name, ColliderShapeKind offered) {
            if (kit::option(name, !mixed_kind && kind == offered)) {
                changed |= each([&](ecs::Entity entity) {
                    return set_collider_shape(registry, history, entity, offered);
                });
            }
        };
        offer("Box", ColliderShapeKind::Box);
        offer("Sphere", ColliderShapeKind::Sphere);
    }

    // Draws the numbers that `numbers` finds in a collider, none in one of another shape.
    const auto edit_numbers = [&](const char* label, auto numbers, kit::NumberOptions options) {
        world::Collider value = shown(); // the shape selector may have replaced it
        const std::span<float> edited = numbers(value);
        const std::vector<float> before(edited.begin(), edited.end());
        for (const ecs::Entity entity : entities) {
            world::Collider other = registry.get<world::Collider>(entity);
            const std::span<const float> theirs = numbers(other);
            for (std::size_t i = 0; i < theirs.size(); ++i) {
                options.mixed |= theirs[i] != before[i] ? 1U << i : 0U;
            }
        }
        const bool any = edited.size() == 3 ? kit::drag3(label, edited.first<3>(), options)
                                            : kit::drag(label, edited.front(), options);
        const WidgetEdit edit = last_widget_edit(label, any);
        if (options.mixed != 0) {
            kit::tooltip(mixed_help(""));
        }
        if (edit.begins) {
            history.begin_edit<PhysicsState>(registry, entities);
        }
        if (any) {
            for (const ecs::Entity entity : entities) {
                world::Collider& collider = registry.get<world::Collider>(entity);
                const std::span<float> theirs = numbers(collider);
                for (std::size_t i = 0; i < theirs.size(); ++i) {
                    if (edited[i] != before[i]) {
                        theirs[i] = edited[i];
                    }
                }
                clamp_collider(collider);
            }
        }
        if (edit.ends) {
            history.end_edit<PhysicsState>(registry);
        }
        changed |= any;
    };
    edit_numbers("Center (m)",
                 [](world::Collider& collider) -> std::span<float> { return xyz(collider.center); },
                 {.speed = kColliderDragSpeed,
                  .limits = kit::Limits{-kMaxColliderCenter, kMaxColliderCenter}});
    const kit::NumberOptions size{.speed = kColliderDragSpeed,
                                  .limits = kit::Limits{kMinColliderSize, kMaxColliderSize}};
    if (collider_shape_kind(shown()) == ColliderShapeKind::Box) {
        edit_numbers(
            "Half Extents (m)",
            [](world::Collider& collider) -> std::span<float> {
                auto* const box = std::get_if<physics::BoxShape>(&collider.shape);
                return box != nullptr ? std::span<float>(xyz(box->half_extents))
                                      : std::span<float>{};
            },
            size);
    } else {
        edit_numbers(
            "Radius (m)",
            [](world::Collider& collider) -> std::span<float> {
                auto* const sphere = std::get_if<physics::SphereShape>(&collider.shape);
                return sphere != nullptr ? std::span<float>(&sphere->radius, 1)
                                         : std::span<float>{};
            },
            size);
    }

    if (std::ranges::any_of(entities, [&](ecs::Entity entity) {
            return registry.has<world::MeshRenderer>(entity);
        })) {
        if (kit::button("Fit to Mesh")) {
            changed |= each([&](ecs::Entity entity) {
                return fit_collider_to_mesh(registry, context.assets, history, entity);
            });
        }
        kit::same_line();
    }
    if (kit::button("Remove Collider")) {
        changed |=
            each([&](ecs::Entity entity) { return remove_collider(registry, history, entity); });
    }
    return changed;
}

bool draw_character_controller_inspector(ecs::Registry& registry,
                                         std::span<const ecs::Entity> entities,
                                         EditHistory& history,
                                         MaterialInspectorContext& /*context*/) {
    draw_warning(character_status_message(registry, entities.back()));
    bool changed = draw_component_fields<world::CharacterController>(registry, entities, history);
    if (kit::button("Remove Character Controller")) {
        changed |= for_each(history, entities, [&](ecs::Entity entity) {
            return remove_character_controller(registry, history, entity);
        });
    }
    return changed;
}

bool draw_camera_inspector(ecs::Registry& registry, std::span<const ecs::Entity> entities,
                           EditHistory& history, MaterialInspectorContext& /*context*/) {
    draw_warning(camera_status_message(registry, entities.back()));
    kit::hint("Play follows the character with it; its Transform is not used.");
    bool changed = draw_component_fields<world::Camera>(registry, entities, history);
    if (kit::button("Remove Camera")) {
        changed |= for_each(history, entities, [&](ecs::Entity entity) {
            return remove_camera(registry, history, entity);
        });
    }
    return changed;
}

} // namespace aurore::editor
