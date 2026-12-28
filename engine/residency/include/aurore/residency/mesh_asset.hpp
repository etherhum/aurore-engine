#pragma once

// engine/residency - the GPU form of a mesh (ADR-0045 Decision 4).

#include <aurore/assets/mesh_data.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/rhi/handles.hpp>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace aurore::assets {

// The GPU-resident form of a MeshData: buffers already uploaded, ready to bind and draw. Owned by
// the residency manager; a render-sync step resolves an entity's MeshRenderer::mesh to one of these
// immediately before drawing.
//
// `vertex_buffer` holds `float pos[3]` per vertex (12 bytes). A mesh imported from a file also has
// `attribute_buffer` (MeshAttributeVertex per vertex, the same vertex order) and the sub-mesh
// table and bounds of its MeshData. A procedural/built-in mesh leaves the attribute buffer and the
// table empty: its draw range is `index_count` from the entity's first_index (see find_sub_mesh).
// `versions` are the simplified versions of a plant (MeshData::versions); their indices follow the
// `index_count` ones of the mesh itself in the same buffer.
struct MeshAsset {
    rhi::BufferHandle vertex_buffer;
    rhi::BufferHandle index_buffer;
    std::uint32_t index_count = 0;
    MeshBounds bounds{};
    rhi::BufferHandle attribute_buffer{};
    std::vector<SubMesh> sub_meshes{};
    std::vector<MeshVersion> versions{};
    rhi::BufferHandle skin_buffer{}; // MeshSkinVertex per vertex; only a skinned mesh has it
    std::uint32_t vertex_count = 0;  // of a skinned mesh, whose streams a compute pass reads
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

// The bytes upload_mesh_bytes copies for `mesh`: positions, then indices, then
// attributes, then the skin of a skinned one.
[[nodiscard]] std::uint64_t mesh_bytes(const MeshData& mesh) noexcept;

// Creates the GPU-only buffers of `mesh`, one for each stream it has, still empty. If any creation
// fails, the device's exception propagates after every buffer created here was destroyed.
[[nodiscard]] MeshAsset create_mesh_buffers(rhi::Device& device, const MeshData& mesh);

// Copies at most `limit` bytes of `mesh` into the buffers of `asset`, starting `offset` bytes into
// the sequence of mesh_bytes(), and returns the bytes copied. Both are multiples of 4.
std::uint64_t upload_mesh_bytes(rhi::Device& device, const MeshAsset& asset, const MeshData& mesh,
                                std::uint64_t offset, std::uint64_t limit);

void destroy_mesh_buffers(rhi::Device& device, const MeshAsset& asset) noexcept;

// Destroys the buffers of `asset` on the way out unless release()d. A guard and not a catch block:
// TD-0005.
class MeshBufferGuard {
public:
    MeshBufferGuard(rhi::Device& device, const MeshAsset& asset) noexcept
        : device_(device), asset_(&asset) {}
    ~MeshBufferGuard() {
        if (asset_ != nullptr) {
            destroy_mesh_buffers(device_, *asset_);
        }
    }
    MeshBufferGuard(const MeshBufferGuard&) = delete;
    MeshBufferGuard& operator=(const MeshBufferGuard&) = delete;
    MeshBufferGuard(MeshBufferGuard&&) = delete;
    MeshBufferGuard& operator=(MeshBufferGuard&&) = delete;
    void release() noexcept {
        asset_ = nullptr;
    }

private:
    rhi::Device& device_;
    const MeshAsset* asset_;
};

} // namespace aurore::assets
