#pragma once

// Which entity's Camera Play follows with (ADR-0029 section 1): a root entity (no parent,
// ADR-0013's root-only rule) whose Camera has valid values; Play uses the first eligible one in
// ascending entity index order and ignores the others. The entity's Transform does not place the
// follow camera, so none is required. This is the only copy of the rule: the camera system
// (0032:T002) chooses with `choose_play_camera` and the editor explains an unused camera with
// `camera_ineligibility_message`. Pure logic over the registry; no ImGui, no physics backend.

#include <aurore/ecs/components.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>

#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>
#include <vector>

namespace aurore::scene {

// Why an entity's camera is not eligible. Checked in this order, so the first failing rule is the
// reason.
enum class CameraIneligibility : std::uint8_t {
    MissingCamera,
    HasParent,
    InvalidCamera,
};

// Finite values inside ADR-0029 section 1's ranges: fov_degrees in [10, 170], 0 < near_plane <
// far_plane, distance in [0.5, 20], pivot_height in [0, 5], -89 <= min_pitch_degrees <
// max_pitch_degrees <= 89, sensitivity in (0, 0.05], follow_damping in [0, 2], collision_radius
// in (0, 1].
[[nodiscard]] bool valid_camera(const ecs::Camera& camera) noexcept;

// The entity's Camera when it is eligible. Valid until the registry's component storage changes.
[[nodiscard]] std::expected<const ecs::Camera*, CameraIneligibility>
classify_camera(const ecs::Registry& registry, ecs::Entity entity);

// A fixed one-line explanation per reason, for display.
[[nodiscard]] std::string_view camera_ineligibility_message(CameraIneligibility reason) noexcept;

// An entity with a Camera that Play does not use: `reason` is its ineligibility, or nullopt for an
// eligible camera that comes after the chosen one.
struct IgnoredCamera {
    ecs::Entity entity;
    std::optional<CameraIneligibility> reason;
};

// The camera Play uses (kNullEntity when no camera is eligible) and every other entity with a
// Camera, both in ascending entity index order.
struct PlayCameraChoice {
    ecs::Entity chosen = ecs::kNullEntity;
    std::vector<IgnoredCamera> ignored;
};

// Reads the registry only (non-const because the component pool is looked up through
// Registry::pool_for, which may create the empty pool; no component value changes).
[[nodiscard]] PlayCameraChoice choose_play_camera(ecs::Registry& registry);

} // namespace aurore::scene
