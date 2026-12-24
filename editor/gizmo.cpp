#define GLM_ENABLE_EXPERIMENTAL
#include "gizmo.hpp"

#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/world_transform.hpp>

#include <glm/glm.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include "edit_history.hpp"
#include "kit/gizmo.hpp"
#include "kit/input.hpp"

namespace aurore::editor {

namespace {
// Persists only the gizmo tool across frames. The selected entity comes
// from Main's SelectionState, not from a panel-owned persistent selection.
kit::GizmoTool g_tool = kit::GizmoTool::Move;
// Whether the previous call was inside a drag that opened a history interaction.
bool g_dragging = false;
} // namespace

bool draw_viewport_gizmo(scene_io::Scene& current_scene, ecs::Entity selected,
                         const core::Mat4& view, const core::Mat4& projection,
                         const kit::Rect& area, EditHistory& history) {
    ecs::Registry& registry = current_scene.registry();

    if (!registry.valid(selected) || !registry.has<world::Transform>(selected) ||
        !registry.has<world::WorldTransform>(selected)) {
        if (g_dragging) { // the target vanished mid-drag: close the interaction
            history.end_transform_edit(registry);
            g_dragging = false;
        }
        return false;
    }

    // Never while a text field owns the keyboard (typing a name must not switch the gizmo mode;
    // ADR-0018 section 1).
    if (!kit::wants_text()) {
        if (kit::letter_pressed('T')) {
            g_tool = kit::GizmoTool::Move;
        }
        if (kit::letter_pressed('E')) {
            g_tool = kit::GizmoTool::Rotate;
        }
        if (kit::letter_pressed('R')) {
            g_tool = kit::GizmoTool::Scale;
        }
    }

    core::Mat4 world_matrix = registry.get<world::WorldTransform>(selected).matrix;

    kit::gizmo(g_tool, view, projection, area, world_matrix);

    // Evaluated after this frame's submission so a press that starts a gizmo
    // drag or lands on a gizmo handle is never also a viewport pick.
    const bool owns_pointer = kit::gizmo_hovered() || kit::gizmo_active();
    if (!kit::gizmo_active()) {
        if (g_dragging) { // drag ended: one entry for the whole drag
            history.end_transform_edit(registry);
            g_dragging = false;
        }
        return owns_pointer;
    }
    if (!g_dragging) { // drag started: the Transform is still the pre-drag value here
        history.begin_transform_edit(registry, selected);
        g_dragging = true;
    }

    // Convert the gizmo's resulting world matrix back to a parent-
    // relative local matrix (research.md Question 4) - a root entity's
    // local and world transforms coincide (no Parent to divide out).
    core::Mat4 local_matrix = world_matrix;
    if (registry.has<world::Parent>(selected)) {
        const ecs::Entity parent = registry.get<world::Parent>(selected).parent;
        if (registry.valid(parent) && registry.has<world::WorldTransform>(parent)) {
            const core::Mat4& parent_world = registry.get<world::WorldTransform>(parent).matrix;
            local_matrix = glm::inverse(parent_world) * world_matrix;
        }
    }

    glm::vec3 scale{};
    glm::quat rotation{};
    glm::vec3 translation{};
    glm::vec3 skew{};
    glm::vec4 perspective{};
    if (!glm::decompose(local_matrix, scale, rotation, translation, skew, perspective)) {
        return owns_pointer; // degenerate matrix (e.g. zero scale mid-drag) - skip this frame's
                             // write-back.
    }

    world::Transform& transform = registry.get<world::Transform>(selected);
    transform.position = translation;
    transform.rotation = rotation;
    transform.scale = scale;
    return owns_pointer;
}

} // namespace aurore::editor
