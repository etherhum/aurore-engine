#pragma once

// engine/assets - the CPU-only asset database (ADR-0045 Decision 4, 0046:T004): the open project,
// its catalog, import and authoring of asset files, and decoding to CPU data. It links no RHI;
// the render side (engine/residency) turns what it returns into GPU objects.

#include <aurore/assets/asset_catalog.hpp>
#include <aurore/assets/asset_metadata.hpp>
#include <aurore/assets/environment_asset.hpp>
#include <aurore/assets/gltf_mesh_importer.hpp>
#include <aurore/assets/material_asset.hpp>
#include <aurore/assets/project.hpp>
#include <aurore/assets/texture_asset.hpp>
#include <aurore/core/asset_id.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::assets {

// Outcome of making an asset usable (ADR-0019 section 6).
enum class ResolveStatus : std::uint8_t {
    Loaded,        // loaded from the project just now
    AlreadyLoaded, // already loaded in this session
    NotInCatalog, // no project open, or the id has no sidecar under Assets/ (stale id/lost sidecar)
    SourceMissing, // the catalog knows the id but its source file is gone
    ImportFailed,  // the source exists but importing it failed; `detail` carries the cause
    WrongKind,     // the catalog knows the id but it is not an asset of the requested kind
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

// What a load returns: the CPU data, or a ResolveResult that is never ok().
template <typename T> using LoadResult = std::expected<T, ResolveResult>;

// Read and decode one source file. A bad file is an error with its cause, never an exception. Any
// thread: they share no state.
[[nodiscard]] LoadResult<ImportedModel> read_mesh(const std::filesystem::path& source);
[[nodiscard]] LoadResult<DecodedImage> read_texture(const std::filesystem::path& source);
[[nodiscard]] LoadResult<HdrImage> read_environment(const std::filesystem::path& source);
// `id` names the material in the error.
[[nodiscard]] LoadResult<MaterialAsset> read_material(core::AssetId id,
                                                      const std::filesystem::path& source);

// Outcome of import_project_mesh.
struct ProjectImport {
    core::AssetId id;
    // Non-fatal findings of a fresh import (see ImportedModel::warnings); empty when the mesh was
    // already loaded.
    std::vector<std::string> warnings;
};

// Outcome of rescan_project.
struct RescanResult {
    // False when no project is open or Assets/ could not be read; the catalog is then unchanged.
    bool ok = false;
    // Human-readable cause when !ok; empty otherwise.
    std::string detail;
};

// Outcome of save_material.
struct SaveResult {
    bool saved = false;
    // The cause when `saved` is false.
    std::string detail;
};

class AssetDatabase;

// A source file whose identity is settled but which is not in the catalog yet, so a caller can
// finish work that may fail (decoding, a GPU upload) first. Without commit() the destructor
// removes the sidecar this import created. Must not outlive its database.
class PendingImport {
public:
    ~PendingImport();
    PendingImport(PendingImport&& other) noexcept;
    PendingImport(const PendingImport&) = delete;
    PendingImport& operator=(const PendingImport&) = delete;
    PendingImport& operator=(PendingImport&&) = delete;

    [[nodiscard]] core::AssetId id() const noexcept {
        return id_;
    }
    // The canonical path of the source file.
    [[nodiscard]] const std::filesystem::path& source() const noexcept {
        return source_;
    }
    // Adds the file to the catalog and keeps its sidecar.
    void commit();

private:
    friend class AssetDatabase;
    PendingImport(AssetDatabase& database, core::AssetId id, AssetKind kind,
                  std::filesystem::path source, std::filesystem::path relative,
                  std::filesystem::path new_sidecar) noexcept;

    AssetDatabase* database_;
    core::AssetId id_;
    AssetKind kind_;
    std::filesystem::path source_;
    std::filesystem::path relative_;
    // The sidecar this import created; empty when the file already had one or after commit().
    std::filesystem::path new_sidecar_;
};

// Main-thread only, like its catalog. It caches no decoded data: each load reads the source.
class AssetDatabase {
public:
    AssetDatabase() = default;
    // PendingImport points at its database.
    AssetDatabase(const AssetDatabase&) = delete;
    AssetDatabase& operator=(const AssetDatabase&) = delete;
    AssetDatabase(AssetDatabase&&) = delete;
    AssetDatabase& operator=(AssetDatabase&&) = delete;
    ~AssetDatabase() = default;

    // Opens `project`: stores it and rebuilds the derived catalog from the `.meta.json` sidecars
    // under its Assets/ folder (a rescan on every call). Scan problems are available through
    // catalog().diagnostics(). Throws std::runtime_error if Assets/ cannot be read; the previous
    // project and catalog then stay.
    void open_project(Project project);

    // Rescans the open project's Assets/ folder and replaces the catalog with the result, so
    // files added or removed outside the editor appear (ADR-0022 section 1); the catalog revision
    // advances. Never throws: with no open project or an unreadable Assets/ folder the old
    // catalog is kept and the cause is returned and logged once.
    [[nodiscard]] RescanResult rescan_project();

    [[nodiscard]] const std::optional<Project>& project() const noexcept {
        return project_;
    }
    [[nodiscard]] const AssetCatalog& catalog() const noexcept {
        return catalog_;
    }

    // The id of the catalog entry whose source is `relative_path` (relative to the open project's
    // Assets/ folder), or nullopt if there is no open project or no such entry.
    [[nodiscard]] std::optional<core::AssetId>
    resolve_path(const std::filesystem::path& relative_path) const;

    // The source file of the catalog entry `id`, which must be of `kind` and exist on disk.
    [[nodiscard]] LoadResult<std::filesystem::path> locate(core::AssetId id, AssetKind kind) const;

    // Read and decode one asset. A bad asset is an error with its cause, never an exception.
    [[nodiscard]] LoadResult<ImportedModel> load_mesh(core::AssetId id) const;
    [[nodiscard]] LoadResult<DecodedImage> load_texture(core::AssetId id) const;
    [[nodiscard]] LoadResult<HdrImage> load_environment(core::AssetId id) const;
    [[nodiscard]] LoadResult<MaterialAsset> load_material(core::AssetId id) const;

    // The imports below take a `source` that must lie under the open project's Assets/ folder
    // (ADR-0019 section 5). Each reuses the file's sidecar or writes a new one beside it and adds
    // the file to the catalog; importing the same file again returns the same id. Each throws
    // std::runtime_error (an ImportError for a refused model) when no project is open, `source` is
    // outside Assets/ or unusable, its sidecar names another kind, or its id already belongs to
    // another file; then nothing the call created remains.

    // Settles the identity of the glTF file `source` without decoding it. The caller decodes and
    // then commits.
    [[nodiscard]] PendingImport begin_project_mesh_import(const std::filesystem::path& source);
    // Imports a glTF file that decodes; the decoded geometry is discarded.
    [[nodiscard]] ProjectImport import_project_mesh(const std::filesystem::path& source);
    // Registers a PNG or JPEG as a texture (ADR-0021 sections 1 and 9). The file is decoded first,
    // so one that cannot be decoded gets no sidecar.
    [[nodiscard]] core::AssetId import_project_texture(const std::filesystem::path& source);
    // Registers a Radiance `.hdr` as an environment (ADR-0023 sections 1 and 2), decoded first.
    [[nodiscard]] core::AssetId import_project_environment(const std::filesystem::path& source);

    // Creates a new material asset (ADR-0021 section 9, "New Material"): writes `material` to
    // `relative_path` (relative to the open project's Assets/ folder, no `..`, ending in
    // ".material.json", not existing yet), mints its sidecar and adds it to the catalog. Throws
    // std::runtime_error when no project is open, the path is unusable or exists, the material is
    // invalid or a file cannot be written; then no file this call created remains.
    [[nodiscard]] core::AssetId create_material_asset(const std::filesystem::path& relative_path,
                                                      const MaterialAsset& material);

    // Writes `material` to the file of the catalog entry `id` (temporary file plus rename) and
    // refreshes the content hash of its sidecar; the identity is untouched.
    [[nodiscard]] SaveResult save_material(core::AssetId id, const MaterialAsset& material) const;

private:
    friend class PendingImport;

    [[nodiscard]] PendingImport begin_import(const std::filesystem::path& source, AssetKind kind,
                                             std::string_view who);

    std::optional<Project> project_;
    AssetCatalog catalog_;
};

} // namespace aurore::assets
