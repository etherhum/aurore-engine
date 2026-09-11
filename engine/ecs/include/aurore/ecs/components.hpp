#pragma once

#include <aurore/core/math.hpp>
#include <aurore/materials/material_instance.hpp>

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

// References the GPU-side mesh data (shared vertex/index buffers, this
// entity's slice of the index buffer) and a material. This is
// engine/ecs's one dependency on another engine module beyond
// aurore_core (spec.md R6) - MaterialInstance is M6's existing type,
// reused unmodified.
//
// Per R6, `engine/ecs` has no dependency on `engine/rhi` - the mesh's
// vertex/index buffers are referenced by opaque numeric id
// (`rhi::BufferHandle::id`, mirrored here without including any RHI
// header), not by `rhi::BufferHandle` itself. A render-sync step
// outside this module (T009 - already depends on `engine/rhi`)
// reconstructs `rhi::BufferHandle{.id = vertex_buffer_id}` from these
// ids to bind/draw.
//
// `material` is a non-owning observer pointer only - MeshRenderer never
// owns or is responsible for destroying the MaterialInstance it points
// to (R6/T008's deferred-destruction discipline: the owning code, e.g.
// a sample's material list or a future scene/asset system, is
// responsible for that lifetime, exactly as it is today for hand-rolled
// per-sample object destruction).
struct MeshRenderer {
    std::uint64_t vertex_buffer_id = 0;
    std::uint64_t index_buffer_id = 0;
    std::uint32_t index_count = 0;
    std::uint32_t first_index = 0;
    materials::MaterialInstance* material = nullptr;
};

} // namespace aurore::ecs
