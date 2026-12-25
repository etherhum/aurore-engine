#include "gizmo.hpp"

#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/world_transform.hpp>

#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "edit_history.hpp"
#include "entity_ops.hpp"

namespace aurore::editor {

namespace {
// One entity of a drag, as it was when the drag began.
struct Dragged {
    ecs::Entity entity;
    world::Transform start;
    core::Vec3 place{}; // in the world
    glm::quat turn{};   // in the world
};
// A history interaction is open during a drag.
struct Drag {
    core::Vec3 pivot{}; // where the main entity was
    glm::quat axes{};   // its rotation then
    std::vector<Dragged> entities;
};
std::optional<Drag> g_drag;

// The rotations down to `entity`, without the scales: a child that is rotated under a parent with
// unequal scales is skewed in its world matrix, which then has no axes at right angles.
glm::quat world_rotation(const ecs::Registry& registry, ecs::Entity entity) {
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F};
    while (registry.valid(entity)) {
        if (registry.has<world::Transform>(entity)) {
            rotation = registry.get<world::Transform>(entity).rotation * rotation;
        }
        entity = registry.has<world::Parent>(entity) ? registry.get<world::Parent>(entity).parent
                                                     : ecs::kNullEntity;
    }
    return glm::normalize(rotation);
}

bool finite(const core::Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

ecs::Entity parent_of(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.has<world::Parent>(entity) ? registry.get<world::Parent>(entity).parent
                                               : ecs::kNullEntity;
}

bool movable(const ecs::Registry& registry, ecs::Entity entity) {
    return registry.valid(entity) && registry.has<world::Transform>(entity) &&
           registry.has<world::WorldTransform>(entity);
}

void begin_drag(const ecs::Registry& registry, std::span<const ecs::Entity> selected,
                const core::Vec3& pivot, const glm::quat& axes, EditHistory& history) {
    Drag drag{.pivot = pivot, .axes = axes, .entities = {}};
    std::vector<ecs::Entity> targets;
    for (const ecs::Entity entity : top_level(registry, selected)) {
        if (movable(registry, entity)) {
            drag.entities.push_back({.entity = entity,
                                     .start = registry.get<world::Transform>(entity),
                                     .place = registry.get<world::WorldTransform>(entity).matrix[3],
                                     .turn = world_rotation(registry, entity)});
            targets.push_back(entity);
        }
    }
    history.begin_edit<world::Transform>(registry, std::span<const ecs::Entity>(targets));
    g_drag = std::move(drag);
}

void end_drag(ecs::Registry& registry, EditHistory& history) {
    const std::uint64_t recorded = history.pushes();
    history.end_edit<world::Transform>(registry);
    if (history.pushes() == recorded) { // it came back: without the noise of the way
        for (const Dragged& dragged : g_drag->entities) {
            if (movable(registry, dragged.entity)) {
                registry.get<world::Transform>(dragged.entity) = dragged.start;
            }
        }
    }
    g_drag.reset();
}

// The position in the space of its parent that puts `entity` at `place`.
void put_at(ecs::Registry& registry, ecs::Entity entity, core::Vec3 place) {
    const ecs::Entity parent = parent_of(registry, entity);
    if (registry.valid(parent) && registry.has<world::WorldTransform>(parent)) {
        place = glm::inverse(registry.get<world::WorldTransform>(parent).matrix) *
                glm::vec4(place, 1.0F);
    }
    if (finite(place)) { // a parent of scale 0 has no inverse
        registry.get<world::Transform>(entity).position = place;
    }
}

} // namespace

bool draw_viewport_gizmo(scene_io::Scene& current_scene, std::span<const ecs::Entity> selected,
                         const core::Mat4& view, const core::Mat4& projection,
                         const kit::Rect& area, const kit::GizmoOptions& options,
                         EditHistory& history) {
    ecs::Registry& registry = current_scene.registry();
    const ecs::Entity main = selected.empty() ? ecs::kNullEntity : selected.back();

    if (!movable(registry, main)) {
        if (g_drag) { // the target vanished mid-drag: close the interaction
            end_drag(registry, history);
        }
        return false;
    }

    const glm::quat rotation = world_rotation(registry, main);
    core::Mat4 world_matrix = glm::mat4_cast(rotation);
    world_matrix[3] = registry.get<world::WorldTransform>(main).matrix[3];
    const core::Vec3 place = world_matrix[3];

    kit::gizmo(options, view, projection, area, world_matrix);

    // Evaluated after this frame's submission so a press that starts a gizmo
    // drag or lands on a gizmo handle is never also a viewport pick.
    const bool handles = options.tool != kit::GizmoTool::None;
    const bool active = handles && kit::gizmo_active();
    const bool owns_pointer = active || (handles && kit::gizmo_hovered());
    if (!active) {
        if (g_drag) { // drag ended: one entry for the whole drag
            end_drag(registry, history);
        }
        return owns_pointer;
    }
    if (!g_drag) { // drag started: the Transforms are still the pre-drag values here
        begin_drag(registry, selected, place, rotation, history);
    }

    // What the handles did since the drag began. Only what the tool changes is written, in the
    // space of the parent: the rest keeps its exact values through a drag. What stands on the pivot
    // stays there when the group turns or grows.
    const core::Vec3 now = world_matrix[3];
    const glm::quat turn =
        glm::normalize(glm::quat_cast(glm::mat3(world_matrix))) * glm::inverse(g_drag->axes);
    const core::Vec3 factors{glm::length(core::Vec3(world_matrix[0])),
                             glm::length(core::Vec3(world_matrix[1])),
                             glm::length(core::Vec3(world_matrix[2]))};
    for (const Dragged& dragged : g_drag->entities) {
        if (!movable(registry, dragged.entity)) {
            continue;
        }
        const core::Vec3 arm = dragged.place - g_drag->pivot;
        const bool on_pivot = arm == core::Vec3(0.0F);
        switch (options.tool) {
        case kit::GizmoTool::None:
            break;
        case kit::GizmoTool::Move:
            put_at(registry, dragged.entity, now + arm);
            break;
        case kit::GizmoTool::Rotate: {
            if (!on_pivot) {
                put_at(registry, dragged.entity, g_drag->pivot + (turn * arm));
            }
            const glm::quat above = world_rotation(registry, parent_of(registry, dragged.entity));
            registry.get<world::Transform>(dragged.entity).rotation =
                glm::normalize(glm::inverse(above) * turn * dragged.turn);
            break;
        }
        case kit::GizmoTool::Scale:
            // The places along the axes of the handles, each size along its own.
            if (!on_pivot) {
                put_at(registry, dragged.entity,
                       g_drag->pivot +
                           (g_drag->axes * (factors * (glm::inverse(g_drag->axes) * arm))));
            }
            registry.get<world::Transform>(dragged.entity).scale = dragged.start.scale * factors;
            break;
        }
    }
    return owns_pointer;
}

} // namespace aurore::editor
