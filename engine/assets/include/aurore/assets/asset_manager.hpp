#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16; project folder, catalog
// resolution and built-in meshes added by spec 0020 T001, ADR-0019).

#include <aurore/assets/asset_catalog.hpp>
#include <aurore/assets/asset_id.hpp>
#include <aurore/assets/gltf_mesh_importer.hpp>
#include <aurore/assets/mesh_asset.hpp>
#include <aurore/assets/project.hpp>
#include <aurore/rhi/device.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace aurore::assets {

// Outcome of AssetManager::resolve (ADR-0019 section 6).
enum class ResolveStatus : std::uint8_t {
    Loaded,        // imported from the project just now
    AlreadyLoaded, // already in the session cache (earlier resolve/load_mesh or a built-in mesh)
    NotInCatalog, // no project open, or the id has no sidecar under Assets/ (stale id/lost sidecar)
    SourceMissing, // the catalog knows the id but its source file is gone
    ImportFailed,  // the source exists but importing it failed; `detail` carries the cause
};

[[nodiscard]] std::string_view to_string(ResolveStatus status) noexcept;

struct ResolveResult {
    ResolveStatus status = ResolveStatus::NotInCatalog;
    // Human-readable cause for every status other than AlreadyLoaded/Loaded.
    std::string detail;

    [[nodiscard]] bool ok() const noexcept {
        return status == ResolveStatus::Loaded || status == ResolveStatus::AlreadyLoaded;
    }
};

// Outcome of AssetManager::import_project_mesh.
struct ProjectImport {
    AssetId id;
    // Non-fatal findings of a fresh import (see ImportedModel::warnings); empty when the mesh was
    // already loaded.
    std::vector<std::string> warnings;
};

// Ties together AssetMetadata's sidecar (T004) and the glTF mesh
// importer (T005) with a simple in-memory AssetId -> MeshAsset cache
// (spec.md R3), plus - since spec 0020 T001 - an optional open Project
// whose derived AssetCatalog lets an AssetId be resolved to its source
// file. Still NOT the dependency-graph/streaming system Phase 12b
// will eventually need.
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
    // one. The id is SESSION-ONLY: it is never persisted and is not
    // resolvable after a relaunch. Content that scenes must reference
    // across launches uses register_builtin_mesh() instead.
    [[nodiscard]] AssetId register_procedural_mesh(MeshAsset asset);

    // Adopts an already-built MeshAsset under a caller-supplied, STABLE
    // id (ADR-0019 section 2: the editor cube's well-known id), so a
    // saved scene's reference resolves again after a relaunch without
    // any file. Throws std::invalid_argument if `id` is null or already
    // present in the cache (built-in ids are registered once, at
    // startup). The caller still owns the GPU buffers, exactly as for a
    // procedural mesh.
    void register_builtin_mesh(AssetId id, MeshAsset asset);

    // Opens `project`: stores it and rebuilds the derived catalog from
    // the `.meta.json` sidecars under its Assets/ folder (a rescan on
    // every call). Meshes already cached stay cached. Scan problems are
    // available through catalog().diagnostics(). Throws
    // std::runtime_error if Assets/ cannot be read.
    void open_project(Project project);

    [[nodiscard]] const std::optional<Project>& project() const noexcept {
        return project_;
    }
    [[nodiscard]] const AssetCatalog& catalog() const noexcept {
        return catalog_;
    }

    // Makes `id` loadable: a cached id is AlreadyLoaded; otherwise the
    // catalog maps it to a source file under the open project's
    // Assets/ folder, which is imported and cached. Never throws for a
    // bad asset - the outcome and cause are returned (ADR-0019 section
    // 6); the caller keeps the referencing entity untouched either way.
    // Resolution never substitutes a different mesh.
    [[nodiscard]] ResolveResult resolve(AssetId id);

    // The id of the catalog entry whose source is `relative_path`
    // (relative to the open project's Assets/ folder), or nullopt if
    // there is no open project or no such entry. Does not load.
    [[nodiscard]] std::optional<AssetId>
    resolve_path(const std::filesystem::path& relative_path) const;

    // Imports the glTF file `source`, which must lie under the open project's Assets/ folder
    // (ADR-0019 section 5, steps 3-5): reuses its sidecar or writes a new one beside it, imports
    // and caches the model unless its id is already cached, and adds the file to the catalog. An
    // id the catalog already maps to a different file is refused. Throws std::runtime_error (an
    // ImportError for a refused file) when no project is open, `source` is outside Assets/, the
    // id is ambiguous or the import fails; then nothing stays cached and a sidecar this call
    // created is removed again. The GPU buffers of a successful import belong to the manager's
    // cache like any other loaded mesh.
    [[nodiscard]] ProjectImport import_project_mesh(const std::filesystem::path& source);

    // Looks up an already-loaded mesh by id - used by a render-sync
    // step (mirrors M10 T009's existing MeshRenderer-buffer-id-
    // resolution pattern) to get actual rhi::BufferHandles to bind/
    // draw. Returns nullptr if `id` isn't loaded this session (e.g. a
    // Scene::load() referenced an asset not yet resolve()'d this
    // session, or - for a procedurally-registered mesh - a stale
    // reference from a previous session entirely) - a documented gap,
    // not silently mishandled: callers should skip drawing that
    // entity, not dereference nullptr (deliberately not logged per-
    // occurrence here - this can legitimately happen every frame for
    // a stale reference, and per-frame log spam would be worse than
    // silence).
    [[nodiscard]] const MeshAsset* find(AssetId id) const noexcept;

    // The node hierarchy of an imported model (ADR-0019 section 3), retained
    // next to its mesh: small CPU data, no GPU. nullptr for an id that is not
    // loaded or has no source file (procedural/built-in meshes).
    [[nodiscard]] const std::vector<ModelNode>* find_nodes(AssetId id) const noexcept;

private:
    // Caches an imported model's mesh and nodes under `id`.
    void adopt_import(AssetId id, ImportedModel model);

    rhi::Device& device_;
    std::unordered_map<AssetId, MeshAsset> cache_;
    std::unordered_map<AssetId, std::vector<ModelNode>> nodes_;
    std::optional<Project> project_;
    AssetCatalog catalog_;
};

} // namespace aurore::assets
