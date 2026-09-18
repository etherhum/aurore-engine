#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16).

#include <aurore/rhi/handles.hpp>

#include <cstdint>

namespace aurore::assets {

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
};

} // namespace aurore::assets
