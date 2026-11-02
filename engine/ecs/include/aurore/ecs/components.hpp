#pragma once

#include <aurore/assets/asset_id.hpp>
#include <aurore/core/math.hpp>
#include <aurore/materials/material_instance.hpp>
#include <aurore/physics/physics_backend.hpp>

#include <array>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>

#include "aurore/ecs/entity.hpp"

namespace aurore::ecs {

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

// Physics dimensions are meters, independent of Transform scale (ADR-0013).
// Runtime body ownership stays in the sample-local synchronization owner.
struct RigidBody {
    physics::MotionType motion_type = physics::MotionType::Static;
    float mass = 1.0F;
    float friction = 0.5F;
    float restitution = 0.0F;
};

struct BoxCollider {
    core::Vec3 half_extents{0.5F, 0.5F, 0.5F};
};

struct SphereCollider {
    float radius = 0.5F;
};

// References an imported/registered mesh asset (spec 0014-asset-
// pipeline-foundation T007, human-approved 2026-09-16) and a material.
// `engine/ecs` gains a dependency on the new `engine/assets` module -
// the same *kind* of cross-module dependency M6 already established
// for `MaterialInstance` below, not a new category of exception, but
// still a real public API change (this replaces M10's original
// `vertex_buffer_id`/`index_buffer_id`/`index_count` fields outright,
// not additively - spec 0014's "Open questions" recommendation: an
// entity's MeshRenderer should mean "render this asset," with buffer
// resolution becoming AssetManager's internal concern, not this
// component's public shape).
//
// `engine/ecs` still has no dependency on `engine/rhi` directly -
// `assets::AssetId` is a plain 128-bit value with no RHI type in its
// own public shape either; a render-sync step outside this module
// (mirrors M10 T009's original buffer-id-resolution pattern) resolves
// `mesh` to actual `rhi::BufferHandle`s via `assets::AssetManager::
// find()` immediately before binding/drawing.
//
// `first_index` is kept (not folded into the asset itself) - a
// sub-range into the referenced asset's own index buffer remains
// meaningful: multiple entities can share one `AssetId` (one physical
// GPU buffer pair) while each drawing a different slice of it, e.g.
// samples/pbr_demo's uniform grid of identically-shaped spheres packed
// into one combined buffer, sliced per-entity by `first_index` alone
// (T007's as-built note - every slice happens to share the same
// count too, which is why no per-entity count field is needed here;
// MeshAsset::index_count already covers it).
//
// `material` is a non-owning observer pointer only - MeshRenderer never
// owns or is responsible for destroying the MaterialInstance it points
// to (R6/T008's deferred-destruction discipline: the owning code, e.g.
// a sample's material list or a future scene/asset system, is
// responsible for that lifetime, exactly as it is today for hand-rolled
// per-sample object destruction).
struct MeshRenderer {
    assets::AssetId mesh;
    std::uint32_t first_index = 0;
    materials::MaterialInstance* material = nullptr;
};

// Light kinds an entity can carry (ADR-0020 section 5): spot lights are a later stage (M23).
// Distinct from lighting::LightType (the GPU array's uint32 tag): `ecs` does not link
// `lighting`, and the conversion lives in the editor's per-frame feed code.
enum class LightType : std::uint8_t {
    Directional = 0,
    Point = 1,
};

// A punctual light on an entity that also carries a Transform (ADR-0020 section 5; Unity's Light
// component, glTF KHR_lights_punctual shape). Data only: a directional light's direction is the
// world transform's -Z axis (scale ignored) and a point light's position is its translation, both
// derived by the consumer from the entity's WorldTransform. `color` is linear RGB, `intensity` a
// unit-less scale of the shaders' existing radiometric convention (no photometric units), `range`
// the point-light radius in meters (ignored for Directional) and `cast_shadows` applies to the one
// directional light that is the sun. Defaults are the values samples/lighting_demo uses; use
// default_light(type) for a type's complete default set.
struct Light {
    LightType type = LightType::Directional;
    std::array<float, 3> color{1.0F, 0.97F, 0.92F};
    float intensity = 0.6F;
    float range = 0.0F;
    bool cast_shadows = true;
};

// The defaults of a freshly created light of `type`, from samples/lighting_demo: its sun (warm
// white, intensity 0.6, shadowed) and its point lights (white, intensity 6, range 2.2 m, no
// shadow; point-light shadows are out of scope).
[[nodiscard]] constexpr Light default_light(LightType type) noexcept {
    if (type == LightType::Point) {
        return Light{.type = LightType::Point,
                     .color = {1.0F, 1.0F, 1.0F},
                     .intensity = 6.0F,
                     .range = 2.2F,
                     .cast_shadows = false};
    }
    return Light{};
}
} // namespace aurore::ecs
