#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16; sub-meshes, the
// attribute stream and the model node list added by spec 0020 T002,
// ADR-0019 section 3).

#include <aurore/core/math.hpp>
#include <aurore/rhi/handles.hpp>

#include <algorithm>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <string>
#include <vector>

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

// One drawable range of a MeshAsset's shared index buffer (ADR-0019 section 3):
// an imported glTF primitive. `first_index` is the value an entity stores in
// world::MeshRenderer::first_index to select it, and its indices are absolute
// vertex indices (the draw passes vertexOffset = 0).
struct SubMesh {
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    MeshBounds bounds{};
};

// Per-vertex data of the optional second stream, parallel to the position
// stream (ADR-0019 section 3: split streams; widened from 20 to 36 bytes by
// 0022:T003, ADR-0021 section 5). The scene renderer binds it as vertex
// stream 1 (0021, ADR-0020 section 3). `tangent` is the glTF tangent: xyz plus
// the handedness w = +-1 (bitangent = cross(normal, tangent.xyz) * w); a vertex
// without UVs or a usable basis carries {0, 0, 0, 0}.
struct MeshAttributeVertex {
    float normal[3];
    float uv[2];
    float tangent[4];
};
static_assert(sizeof(MeshAttributeVertex) == 36, "the attribute stream stride is part of ADR-0021");
static_assert(offsetof(MeshAttributeVertex, normal) == 0);
static_assert(offsetof(MeshAttributeVertex, uv) == 12);
static_assert(offsetof(MeshAttributeVertex, tangent) == 20);

// The runtime, GPU-resident form of an imported mesh (spec.md R2/R3) -
// vertex/index buffers already uploaded via rhi::Device::create_buffer,
// ready to bind/draw. Owned by AssetManager's cache (T006); a
// render-sync step resolves an entity's MeshRenderer::mesh (an
// AssetId, T007) to one of these immediately before binding/drawing,
// mirroring M10 T009's existing buffer-id-resolution pattern.
//
// `vertex_buffer` holds `float pos[3]` per vertex (12 bytes). A mesh imported
// from a file also has `attribute_buffer` (MeshAttributeVertex per vertex, the
// same vertex order) and a non-empty `sub_meshes` table sorted strictly
// ascending by `first_index`; `bounds` is then the union of the sub-meshes'
// bounds (invalid if any sub-mesh bounds are invalid). A procedural/built-in
// mesh leaves both empty: its draw range is `index_count` from the entity's
// first_index (see find_sub_mesh).
struct MeshAsset {
    rhi::BufferHandle vertex_buffer;
    rhi::BufferHandle index_buffer;
    std::uint32_t index_count = 0;
    MeshBounds bounds{};
    rhi::BufferHandle attribute_buffer{};
    std::vector<SubMesh> sub_meshes{};
};

// The range an entity with `first_index` draws, or nullopt when it draws
// nothing (ADR-0019 clarifications). A mesh with an empty sub-mesh table keeps
// the legacy meaning - `{first_index, asset.index_count, asset.bounds}`, so
// samples that share one asset between slices of equal size are unchanged. A
// non-empty table returns the entry whose `first_index` is exactly the
// argument; no match is nullopt - never a silently different range.
[[nodiscard]] inline std::optional<SubMesh> find_sub_mesh(const MeshAsset& asset,
                                                          std::uint32_t first_index) {
    if (asset.sub_meshes.empty()) {
        return SubMesh{
            .first_index = first_index, .index_count = asset.index_count, .bounds = asset.bounds};
    }
    const auto it =
        std::ranges::lower_bound(asset.sub_meshes, first_index, {}, &SubMesh::first_index);
    if (it == asset.sub_meshes.end() || it->first_index != first_index) {
        return std::nullopt;
    }
    return *it;
}

// One node of an imported model's hierarchy (ADR-0019 section 3), local to its
// parent: the node's TRS (a glTF `matrix` is decomposed), never baked into the
// geometry. `parent` indexes the node list (always smaller than the node's own
// index, so parents precede children) or is -1 for a root. `sub_meshes` are
// indices into MeshAsset::sub_meshes drawn by this node (empty for a group).
struct ModelNode {
    std::string name;
    std::int32_t parent = -1;
    core::Vec3 translation{0.0F, 0.0F, 0.0F};
    glm::quat rotation{1.0F, 0.0F, 0.0F, 0.0F}; // identity (w, x, y, z)
    core::Vec3 scale{1.0F, 1.0F, 1.0F};
    std::vector<std::uint32_t> sub_meshes;
};

} // namespace aurore::assets
