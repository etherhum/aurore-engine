#define GLM_ENABLE_EXPERIMENTAL
#include "gizmo.hpp"

#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/world_transform.hpp>

// clang-format off
#include <imgui.h>
#include <ImGuizmo.h>
// clang-format on
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include "edit_history.hpp"

namespace aurore::editor {

namespace {
// Persists only the gizmo operation across frames. The selected entity comes
// from Main's SelectionState, not from a panel-owned persistent selection.
ImGuizmo::OPERATION g_operation = ImGuizmo::TRANSLATE;
// Whether the previous call was inside a drag that opened a history interaction.
bool g_dragging = false;
} // namespace

bool draw_viewport_gizmo(scene_io::Scene& current_scene, ecs::Entity selected,
                         const core::Mat4& view, const core::Mat4& projection, float rect_x,
                         float rect_y, float rect_width, float rect_height, EditHistory& history) {
    ecs::Registry& registry = current_scene.registry();

    if (!registry.valid(selected) || !registry.has<world::Transform>(selected) ||
        !registry.has<world::WorldTransform>(selected)) {
        if (g_dragging) { // the target vanished mid-drag: close the interaction
            history.end_transform_edit(registry);
            g_dragging = false;
        }
        return false;
    }

    // Keyboard shortcuts - mirrors ImGuizmo's own documented T/E/R
    // example exactly, but never while a text field owns the keyboard
    // (typing a name must not switch the gizmo mode; ADR-0018 section 1).
    if (!ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_T)) {
            g_operation = ImGuizmo::TRANSLATE;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_E)) {
            g_operation = ImGuizmo::ROTATE;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_R)) {
            g_operation = ImGuizmo::SCALE;
        }
    }

    ImGuizmo::SetDrawlist();
    ImGuizmo::SetRect(rect_x, rect_y, rect_width, rect_height);

    // `projection` has Vulkan's Y-flip baked in (core::perspective(),
    // correct for rendering) - ImGuizmo's own screen-space math assumes
    // a standard (OpenGL-convention) projection and doesn't expect this,
    // which without undoing it here caused exactly two symptoms found
    // during T004b manual verification: inverted vertical drag direction
    // on translate, and visibly distorted/elongated shapes while
    // rotating (ImGuizmo's internal rotation-circle math depends on a
    // correctly-oriented projection). Un-flip a local copy for ImGuizmo
    // only - the `projection` used for actual rendering is untouched.
    core::Mat4 gizmo_projection = projection;
    gizmo_projection[1][1] *= -1.0F;

    core::Mat4 world_matrix = registry.get<world::WorldTransform>(selected).matrix;

    ImGuizmo::Manipulate(glm::value_ptr(view), glm::value_ptr(gizmo_projection), g_operation,
                         ImGuizmo::WORLD, glm::value_ptr(world_matrix));

    // Evaluated after this frame's submission so a press that starts a gizmo
    // drag or lands on a gizmo handle is never also a viewport pick.
    const bool owns_pointer = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    if (!ImGuizmo::IsUsing()) {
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
