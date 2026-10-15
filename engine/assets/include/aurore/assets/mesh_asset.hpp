#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16).

#include <aurore/core/math.hpp>
#include <aurore/rhi/handles.hpp>

#include <cstdint>

namespace aurore::assets {

// Axis-aligned bounds of a mesh's vertex positions in the mesh's own local
// space (ADR-0011's 2026-10-15 amendment, approved by ADR-0018 section 4).
// Six floats plus a flag - no per-vertex data is retained. `valid` is false
// for a mesh whose producer did not compute bounds (the default), so a
// consumer must never treat a zero box as a measurement.
struct MeshBounds {
    core::Vec3 min{0.0F, 0.0F, 0.0F};
    core::Vec3 max{0.0F, 0.0F, 0.0F};
    bool valid = false;
};

// The runtime, GPU-resident form of an imported mesh (spec.md R2/R3) -
// vertex/index buffers already uploaded via rhi::Device::create_buffer,
// ready to bind/draw. Owned by AssetManager's cache (T006); a
// render-sync step resolves an entity's MeshRenderer::mesh (an
// AssetId, T007) to one of these immediately before binding/drawing,
// mirroring M10 T009's existing buffer-id-resolution pattern.
struct MeshAsset {
    rhi::BufferHandle vertex_buffer;
    rhi::BufferHandle index_buffer;
    std::uint32_t index_count = 0;
    MeshBounds bounds{};
};

} // namespace aurore::assets
