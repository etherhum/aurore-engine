#pragma once

#include <aurore/core/asset_id.hpp>
#include <aurore/core/light_units.hpp>
#include <aurore/core/math.hpp>
#include <aurore/physics/types.hpp>

#include <array>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>

#include "aurore/ecs/entity.hpp"
#include "aurore/world/terrain_data.hpp"

namespace aurore::world {

// The engine's first real components (M10, spec 0010 R7). Plain structs
// with no GPU-layout `static_assert` requirements (plan.md's "Data
// layout") - unlike LightData/ShadowCascadeData, these are never
// uploaded to a GPU buffer directly; a per-frame "render sync" step
// (T009) reads them to populate the existing per-draw push-constant/
// uniform data samples already construct.

// A local-to-world transform: position, rotation (quaternion, avoids
// gimbal lock/gives well-defined interpolation), and non-uniform scale.
struct Transform {
    core::Vec3 position{0.0F, 0.0F, 0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F}; // identity (w, x, y, z)
    core::Vec3 scale{1.0F, 1.0F, 1.0F};
};

// Physics dimensions are meters, independent of Transform scale (ADR-0013, ADR-0025). Runtime
// body ownership stays with the synchronization owner (the sample's PhysicsSync until M26).
struct RigidBody {
    physics::MotionType motion_type = physics::MotionType::Static;
    float mass = 1.0F;
    float friction = 0.5F;
    float restitution = 0.0F;
};

// The one collision shape of an entity (ADR-0025): a box or a sphere (physics::Shape) whose centre
// is `center` meters from the entity's origin, in the entity's local axes. One component per
// entity, so "exactly one collider" holds by construction. A mesh is never given one
// automatically.
struct Collider {
    core::Vec3 center{0.0F, 0.0F, 0.0F};
    physics::Shape shape{physics::BoxShape{}};
    friend bool operator==(const Collider&, const Collider&) = default;
};

// The player character of an entity (ADR-0028 section 4): an upright capsule whose feet are at the
// entity's origin, in meters, and its movement values. Play spawns one character from it
// (simulation::CharacterSystem); an entity with it is not also a physics body. Valid values
// (valid_character_controller): finite, radius > 0, height >= 2 * radius, both speeds in
// [0, kMaxCharacterSpeed], acceleration >= 0, jump_height >= 0, max_slope_degrees in (0, 90),
// step_height >= 0.
struct CharacterController {
    float radius = 0.3F;
    float height = 1.8F; // total, the feet at the entity's origin
    float walk_speed = 5.0F;
    float run_speed = 5.0F;    // while the action `run` is held (ADR-0057 Decision 6)
    float acceleration = 0.0F; // m/s^2 on the ground; 0 reaches the speed at once
    float jump_height = 1.0F;
    float max_slope_degrees = 45.0F;
    float step_height = 0.3F;
    friend bool operator==(const CharacterController&, const CharacterController&) = default;
};

// The highest authored speed, walking or running, meters per second (ADR-0028 section 5: no wall is
// passed through up to it).
inline constexpr float kMaxCharacterSpeed = 20.0F;

// The Play follow camera's settings (ADR-0029 section 1). The entity's Transform does not place
// the camera: in Play it orbits the character (simulation's camera system, 0032:T002), so the
// component may sit on any root entity, including the character's. Angles in degrees, lengths in
// meters, the follow damping in seconds, the sensitivity in radians per `look` count. Valid values
// (valid_camera, the ranges below): finite, fov_degrees in [10, 170], 0 < near_plane <
// far_plane, distance in [0.5, 20], pivot_height in [0, 5], -89 <= min_pitch_degrees <
// max_pitch_degrees <= 89 (pitch is the elevation above the pivot's horizontal plane), sensitivity
// in (0, 0.05], follow_damping in [0, 2] (0 follows at once), collision_radius in (0, 1].
struct Camera {
    float fov_degrees = 60.0F;
    float near_plane = 0.1F;  // saved as "near"
    float far_plane = 200.0F; // saved as "far"
    float distance = 4.0F;
    float pivot_height = 1.6F; // above the character's feet
    float min_pitch_degrees = -60.0F;
    float max_pitch_degrees = 70.0F;
    float sensitivity = 0.0025F;
    float follow_damping = 0.1F;
    float collision_radius = 0.2F;
    friend bool operator==(const Camera&, const Camera&) = default;
};

// The valid ranges of Camera (ADR-0029 section 1).
inline constexpr float kMinCameraFovDegrees = 10.0F;
inline constexpr float kMaxCameraFovDegrees = 170.0F;
inline constexpr float kMinCameraDistance = 0.5F;
inline constexpr float kMaxCameraDistance = 20.0F;
inline constexpr float kMaxCameraPivotHeight = 5.0F;
inline constexpr float kMaxCameraPitchDegrees = 89.0F; // the limits lie in [-89, 89]
inline constexpr float kMaxCameraSensitivity = 0.05F;
inline constexpr float kMaxCameraFollowDamping = 2.0F;
inline constexpr float kMaxCameraCollisionRadius = 1.0F;

// References an imported/registered mesh asset (spec 0014-asset-
// pipeline-foundation T007, human-approved 2026-09-16).
// The world stores a core::AssetId. The editor resolves it through the asset manager
// when preparing draw data (ADR-0042).
//
// `first_index` is kept (not folded into the asset itself) - a
// sub-range into the referenced asset's own index buffer remains
// meaningful: multiple entities can share one `AssetId` (one physical
// GPU buffer pair) while each drawing a different slice of it, e.g.
// the retired pbr_demo sample's grid of identically-shaped spheres packed
// into one combined buffer, sliced per-entity by `first_index` alone
// (T007's as-built note - every slice happens to share the same
// count too, which is why no per-entity count field is needed here;
// MeshAsset::index_count already covers it).
//
// The surface material is not a field here: it is the optional MaterialRef component below
// (ADR-0021 section 6). The former non-owning `MaterialInstance*` observer was removed; nothing
// in the scene refers to a runtime GPU object.
struct MeshRenderer {
    core::AssetId mesh;
    std::uint32_t first_index = 0;
};

// The material asset an entity's mesh is drawn with (ADR-0021 section 6): a stable asset id only,
// never a runtime pointer, bindless slot or material-table index. Optional: an entity without it
// draws with the session default material tinted by the editor's DemoColor. An id that does not
// resolve to a loadable material is kept (so a save loses nothing) and draws the editor's error
// material. Entity-level: an imported model has one entity per primitive-bearing node (or per
// primitive), so one entity's reference is a per-primitive assignment (ADR-0019 section 3).
struct MaterialRef {
    core::AssetId material;
};

// Light kinds an entity can carry (ADR-0020 section 5, ADR-0058).
// Distinct from lighting::LightType (the GPU array's uint32 tag): `world` does not link
// `lighting`, and the conversion lives in the editor's per-frame feed code.
enum class LightType : std::uint8_t {
    Directional = 0,
    Point = 1,
    Spot = 2,
};

// A punctual light on an entity that also carries a Transform (ADR-0020 section 5; Unity's Light
// component, glTF KHR_lights_punctual shape). Data only: the direction of a directional light and
// of a spot is the world transform's -Z axis (scale ignored) and the position of a point light and
// of a spot is its translation, both derived by the consumer from the entity's WorldTransform.
// `color` is linear RGB, `intensity` is physical (ADR-0033 section 5): illuminance in lux for a
// directional light, luminous intensity in candela for a point light and for the middle of a spot;
// `range` the distance in meters that a point light or a spot reaches, and `cast_shadows` applies
// to spots and to the one directional light that is the sun. The angles are those of a spot's whole
// cone, in degrees: full brightness inside the inner one, none outside the outer one, and the inner
// one never exceeds the outer one. `fog_strength` scales what a point light or a spot adds to the
// fog, not to surfaces. A type ignores the values it does not name here. The defaults of the
// directional and the point light are the values samples/lighting_demo used before the physical
// units, times core::kRelativeIntensityScale, so a fresh light looks as it did at the default
// exposure; use default_light(type) for a type's complete default set.
struct Light {
    LightType type = LightType::Directional;
    std::array<float, 3> color{1.0F, 0.97F, 0.92F};
    float intensity = 0.6F * core::kRelativeIntensityScale;
    float range = 0.0F;
    bool cast_shadows = true;
    float inner_angle_degrees = 30.0F;
    float outer_angle_degrees = 45.0F;
    float fog_strength = 1.0F;

    [[nodiscard]] friend bool operator==(const Light&, const Light&) = default;
};

// The defaults of a freshly created light of `type`, from samples/lighting_demo: its sun (warm
// white, 0.6 K lux, shadowed) and its point lights (white, 6 K candela, range 2.2 m, no shadow;
// point-light shadows are out of scope), K = core::kRelativeIntensityScale. A spot is a point light
// that reaches 10 m, with a shadow (working values, 0025:T006).
[[nodiscard]] constexpr Light default_light(LightType type) noexcept {
    if (type == LightType::Point) {
        return Light{.type = LightType::Point,
                     .color = {1.0F, 1.0F, 1.0F},
                     .intensity = 6.0F * core::kRelativeIntensityScale,
                     .range = 2.2F,
                     .cast_shadows = false};
    }
    if (type == LightType::Spot) {
        return Light{.type = LightType::Spot,
                     .color = {1.0F, 1.0F, 1.0F},
                     .intensity = 6.0F * core::kRelativeIntensityScale,
                     .range = 10.0F};
    }
    return Light{};
}
} // namespace aurore::world
