#pragma once

// Play camera authoring for the Inspector (ADR-0029 section 1): the widget limits, the clamp, Add
// Component > Camera and its removal, each applied and recorded as one PhysicsEdit (the history
// entry of the entity's physics and Play components), and the "why Play does not use it" message.
// ImGui-free so every rule is testable; the widgets live in inspector_panel.cpp.

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/world/components.hpp>

#include <optional>
#include <string>

namespace aurore::editor {

class EditHistory;

// Add Component > Camera (the component defaults) and its removal. Each records one PhysicsEdit;
// it returns false and records nothing for an invalid entity or when the component is already
// present (add) or absent (remove).
bool add_camera(ecs::Registry& registry, EditHistory& history, ecs::Entity entity);
bool remove_camera(ecs::Registry& registry, EditHistory& history, ecs::Entity entity);

// Why the entity's camera is not used by Play, for the Inspector: the eligibility reason
// (world::camera_ineligibility_message), or, for an eligible camera, that Play uses another one
// (the first eligible camera in ascending entity index order, world::choose_play_camera). nullopt
// for the camera Play uses and for an entity without a Camera.
[[nodiscard]] std::optional<std::string> camera_status_message(const ecs::Registry& registry,
                                                               ecs::Entity entity);

} // namespace aurore::editor
