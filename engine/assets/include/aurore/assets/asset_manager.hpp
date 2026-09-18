#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16).

#include <aurore/assets/asset_id.hpp>
#include <aurore/assets/mesh_asset.hpp>
#include <aurore/rhi/device.hpp>

#include <filesystem>
#include <unordered_map>

namespace aurore::assets {

// Ties together AssetMetadata's sidecar (T004) and the glTF mesh
// importer (T005) with a simple in-memory AssetId -> MeshAsset cache
// (spec.md R3) - NOT the full dependency-graph/streaming system Phase
// 12b will eventually need, just enough to avoid re-importing/
// re-uploading the same mesh twice in one session.
class AssetManager {
public:
    explicit AssetManager(rhi::Device& device) : device_(device) {}

    // Mints/reads `gltf_path`'s sidecar (T004), imports it via
    // import_gltf_mesh() (T005) if this AssetId isn't already cached,
    // and returns the AssetId either way. A second call with the same
    // path returns the same AssetId without re-importing/re-uploading
    // (R3).
    [[nodiscard]] AssetId load_mesh(const std::filesystem::path& gltf_path);

    // Adopts an already-built MeshAsset (e.g. a procedurally-generated
    // mesh with no source file at all - samples/pbr_demo's UV-sphere
    // grid, T007's as-built note) under a freshly-minted AssetId, so
    // non-file-backed content can still be referenced via
    // ecs::MeshRenderer's AssetId-only field exactly like an imported
    // one. Not part of spec.md's original design (file-backed import
    // only) - added during T007 when migrating existing procedural-
    // mesh samples revealed this gap.
    [[nodiscard]] AssetId register_procedural_mesh(MeshAsset asset);

    // Looks up an already-loaded mesh by id - used by a render-sync
    // step (mirrors M10 T009's existing MeshRenderer-buffer-id-
    // resolution pattern) to get actual rhi::BufferHandles to bind/
    // draw. Returns nullptr if `id` isn't loaded this session (e.g. a
    // Scene::load() referenced an asset never explicitly load_mesh()'d
    // this session, or - for a procedurally-registered mesh,
    // register_procedural_mesh() above - a stale reference from a
    // previous session entirely, since a procedural AssetId is never
    // persisted/stable across relaunches unlike a real imported
    // asset's sidecar-backed id) - a documented gap, not silently
    // mishandled: callers should skip drawing that entity, not
    // dereference nullptr (deliberately not logged per-occurrence here
    // - this can legitimately happen every frame for a stale
    // reference, and per-frame log spam would be worse than silence).
    [[nodiscard]] const MeshAsset* find(AssetId id) const noexcept;

private:
    rhi::Device& device_;
    std::unordered_map<AssetId, MeshAsset> cache_;
};

} // namespace aurore::assets
