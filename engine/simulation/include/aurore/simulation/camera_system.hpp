#pragma once

#include <aurore/core/camera.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/world/components.hpp>

#include <optional>

namespace aurore::ecs {
class Registry;
}

namespace aurore::simulation {

// The pitch the follow camera starts with, degrees above the pivot's horizontal plane (ADR-0029
// section 2), clamped to the camera's limits.
inline constexpr float kCameraInitialPitchDegrees = 15.0F;
// The time constant of the boom's return to its full length after an obstruction cleared, seconds
// (ADR-0029 section 3, a code default).
inline constexpr float kCameraReturnSeconds = 0.3F;

// The fraction of a gap that an exact per-tick exponential with time constant `seconds` closes in
// one physics::kFixedTickSeconds tick: 1 - exp(-tick / seconds), and 1 for seconds <= 0 (follows at
// once).
[[nodiscard]] float camera_tick_fraction(float seconds) noexcept;

// The unit direction the camera looks along, from the camera toward the pivot, for a yaw (radians
// about +Y, the convention of planar_move_direction: yaw 0 looks along -Z) and a pitch (radians,
// the camera's elevation above the pivot: positive looks down).
[[nodiscard]] core::Vec3 camera_view_direction(float yaw_radians, float pitch_radians) noexcept;

// The follow camera's runtime state after a tick (ADR-0029 section 2): what view() renders from.
// Display interpolation (ADR-0030 section 5) blends two of these.
struct CameraPose {
    core::Vec3 pivot{0.0F, 0.0F, 0.0F};
    float yaw = 0.0F;   // radians, unwrapped (it accumulates `look`)
    float pitch = 0.0F; // radians
    float boom = 0.0F;  // meters
    friend bool operator==(const CameraPose&, const CameraPose&) = default;
};

// The third-person follow camera of Play (ADR-0029 sections 2, 3 and 5) for one single-threaded
// registry/backend pair, with the same lifetime rules as CharacterSystem (one per pair, reset or
// destroyed before either goes). It never writes to the registry or the backend: its yaw, pitch,
// smoothed pivot and boom length are runtime state only.
//
// Per tick, in this order (ADR-0029 section 5):
//   1. apply_look(tick_actions): turns the yaw and pitch from `look`; the caller then hands yaw()
//      to CharacterSystem::set_reference_yaw before CharacterSystem::before_tick.
//   2. the character and physics tick (CharacterSystem::before_tick, PhysicsSync::tick,
//      CharacterSystem::after_tick).
//   3. follow(character): moves the pivot toward the character's feet plus pivot_height and fits
//      the boom with a sphere cast so the camera never ends inside a body.
//
// The camera's settings are its entity's world::Camera, re-read every tick (an edit applies at
// once). start() chooses the camera with world::choose_play_camera; an entity that is destroyed or
// loses its eligibility loses the camera (one warning) and no other camera is chosen until the
// next start().
class CameraSystem final {
public:
    CameraSystem(ecs::Registry& registry, const physics::PhysicsBackend& backend);

    // Chooses the registry's camera and places it behind `character` at once: the yaw is
    // `initial_yaw_radians` (the editor view's), the pitch kCameraInitialPitchDegrees clamped to
    // the limits, the pivot on the character's feet plus pivot_height and the boom at full length
    // after the first obstruction test. Logs one warning per ignored camera (with its reason). No
    // camera, or a `character` without a Transform, leaves the system inactive; only an ignored
    // camera is logged.
    void start(ecs::Entity character, float initial_yaw_radians);

    // Step 1 of the tick: yaw -= look.x * sensitivity and pitch -= look.y * sensitivity (mouse
    // right turns right, mouse up looks up), pitch clamped to the camera's limits. No smoothing.
    void apply_look(const input::ActionState& tick_actions);

    // Step 3 of the tick: the pivot closes camera_tick_fraction(follow_damping) of its gap to the
    // character's feet plus pivot_height, then a collision_radius sphere is cast from the pivot
    // toward the desired camera position over `distance`: a hit nearer than the current boom
    // shortens it at once; otherwise the boom closes camera_tick_fraction(kCameraReturnSeconds) of
    // its gap toward `distance`, never beyond the hit. A `character` without a Transform (deleted,
    // or no character) leaves the pivot where it is and still fits the boom.
    void follow(ecs::Entity character);

    // Deactivates the system.
    void reset() noexcept;

    [[nodiscard]] bool active() const noexcept {
        return camera_entity_ != ecs::kNullEntity;
    }
    // The chosen camera's entity, or ecs::kNullEntity.
    [[nodiscard]] ecs::Entity camera_entity() const noexcept {
        return camera_entity_;
    }
    [[nodiscard]] float yaw() const noexcept {
        return yaw_;
    }
    [[nodiscard]] float pitch() const noexcept {
        return pitch_;
    }
    [[nodiscard]] core::Vec3 pivot() const noexcept {
        return pivot_;
    }
    [[nodiscard]] float boom() const noexcept {
        return boom_;
    }
    [[nodiscard]] CameraPose pose() const noexcept {
        return {.pivot = pivot_, .yaw = yaw_, .pitch = pitch_, .boom = boom_};
    }

    // The camera to render with while active: at the pivot minus the view direction times the
    // boom, looking along the view direction (its target is one meter ahead, so a zero boom still
    // has a defined view), with the component's field of view and clip planes and `aspect`.
    [[nodiscard]] std::optional<core::Camera> view(float aspect) const;
    // The same view from `pose` instead of the current state (a display pose, ADR-0030 section 5),
    // with the chosen camera's settings; nullopt while inactive.
    [[nodiscard]] std::optional<core::Camera> view(float aspect, const CameraPose& pose) const;

private:
    // The camera's settings if its entity still has an eligible one; otherwise logs once and
    // resets.
    [[nodiscard]] const world::Camera* settings();
    void clamp_pitch(const world::Camera& camera) noexcept;
    void fit_boom(const world::Camera& camera, bool snap);
    [[nodiscard]] std::optional<core::Vec3> pivot_target(ecs::Entity character,
                                                         const world::Camera& camera) const;

    ecs::Registry& registry_;
    const physics::PhysicsBackend& backend_;
    ecs::Entity camera_entity_ = ecs::kNullEntity;
    world::Camera camera_{};
    float yaw_ = 0.0F;
    float pitch_ = 0.0F;
    core::Vec3 pivot_{0.0F, 0.0F, 0.0F};
    float boom_ = 0.0F;
};

} // namespace aurore::simulation
