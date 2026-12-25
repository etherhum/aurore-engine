#include "gizmo.hpp"

#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/world_transform.hpp>

#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>

#include "edit_history.hpp"

namespace aurore::editor {

namespace {
// The scale of the entity when the drag began: a history interaction is open during a drag.
std::optional<core::Vec3> g_dragged_scale;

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

} // namespace

bool draw_viewport_gizmo(scene_io::Scene& current_scene, ecs::Entity selected,
                         const core::Mat4& view, const core::Mat4& projection,
                         const kit::Rect& area, const kit::GizmoOptions& options,
                         EditHistory& history) {
    ecs::Registry& registry = current_scene.registry();

    if (!registry.valid(selected) || !registry.has<world::Transform>(selected) ||
        !registry.has<world::WorldTransform>(selected)) {
        if (g_dragged_scale) { // the target vanished mid-drag: close the interaction
            history.end_edit<world::Transform>(registry);
            g_dragged_scale.reset();
        }
        return false;
    }

    const glm::quat rotation = world_rotation(registry, selected);
    core::Mat4 world_matrix = glm::mat4_cast(rotation);
    world_matrix[3] = registry.get<world::WorldTransform>(selected).matrix[3];

    kit::gizmo(options, view, projection, area, world_matrix);

    // Evaluated after this frame's submission so a press that starts a gizmo
    // drag or lands on a gizmo handle is never also a viewport pick.
    const bool handles = options.tool != kit::GizmoTool::None;
    const bool active = handles && kit::gizmo_active();
    const bool owns_pointer = active || (handles && kit::gizmo_hovered());
    if (!active) {
        if (g_dragged_scale) { // drag ended: one entry for the whole drag
            history.end_edit<world::Transform>(registry);
            g_dragged_scale.reset();
        }
        return owns_pointer;
    }
    world::Transform& transform = registry.get<world::Transform>(selected);
    if (!g_dragged_scale) { // drag started: the Transform is still the pre-drag value here
        history.begin_edit<world::Transform>(registry, selected);
        g_dragged_scale = transform.scale;
    }

    // Only what the tool changes is written, in the space of the parent: the rest keeps its exact
    // values through a drag.
    switch (options.tool) {
    case kit::GizmoTool::None:
        break;
    case kit::GizmoTool::Move: {
        core::Vec3 position = world_matrix[3];
        if (registry.has<world::Parent>(selected)) {
            const ecs::Entity parent = registry.get<world::Parent>(selected).parent;
            if (registry.valid(parent) && registry.has<world::WorldTransform>(parent)) {
                position = glm::inverse(registry.get<world::WorldTransform>(parent).matrix) *
                           glm::vec4(position, 1.0F);
            }
        }
        if (finite(position)) { // a parent of scale 0 has no inverse
            transform.position = position;
        }
        break;
    }
    case kit::GizmoTool::Rotate: {
        const glm::quat turned = glm::normalize(glm::quat_cast(glm::mat3(world_matrix)));
        const glm::quat parent = rotation * glm::inverse(glm::normalize(transform.rotation));
        transform.rotation = glm::normalize(glm::inverse(parent) * turned);
        break;
    }
    case kit::GizmoTool::Scale:
        for (int axis = 0; axis < 3; ++axis) {
            transform.scale[axis] =
                (*g_dragged_scale)[axis] * glm::length(core::Vec3(world_matrix[axis]));
        }
        break;
    }
    return owns_pointer;
}

} // namespace aurore::editor
