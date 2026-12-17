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

// The widget limits that ADR-0029 section 1 leaves open (0032:T001a; unmeasured initial
// constants). The other limits are the component's ranges (world::kMinCameraFovDegrees and the
// rest). Every value inside them is valid (world::valid_camera) once clamp_camera has kept the
// far plane beyond the near plane and the pitch limits apart.
inline constexpr float kMinCameraNearPlane = 0.01F; // meters
inline constexpr float kMaxCameraNearPlane = 10.0F;
inline constexpr float kMaxCameraFarPlane = 10000.0F;
// The smallest far - near and max - min pitch gaps the clamp keeps.
inline constexpr float kMinCameraPlaneGap = 0.01F;        // meters
inline constexpr float kMinCameraPitchGapDegrees = 1.0F;  // degrees
inline constexpr float kMinCameraSensitivity = 0.0001F;   // radians per `look` count
inline constexpr float kMinCameraCollisionRadius = 0.01F; // meters

// Brings the values inside the limits. A non-finite value takes the component default before
// clamping. The near plane wins over the far plane (the far plane is raised to near +
// kMinCameraPlaneGap) and the lower pitch limit over the upper one (the upper limit is raised to
// min + kMinCameraPitchGapDegrees; the lower limit is at most 89 - that gap), as the character's
// radius wins over its height.
void clamp_camera(world::Camera& camera) noexcept;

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
