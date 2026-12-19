#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16; project folder, catalog
// resolution and built-in meshes added by spec 0020 T001, ADR-0019).

#include <aurore/assets/asset_catalog.hpp>
#include <aurore/assets/asset_metadata.hpp>
#include <aurore/assets/environment_asset.hpp>
#include <aurore/assets/gltf_mesh_importer.hpp>
#include <aurore/assets/material_asset.hpp>
#include <aurore/assets/mesh_asset.hpp>
#include <aurore/assets/project.hpp>
#include <aurore/assets/texture_asset.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/materials/material_instance.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/device.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace aurore::assets {

// Outcome of AssetManager::resolve (ADR-0019 section 6).
enum class ResolveStatus : std::uint8_t {
    Loaded,        // imported from the project just now
    AlreadyLoaded, // already in the session cache (earlier resolve/load_mesh or a built-in mesh)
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

// Outcome of AssetManager::import_project_mesh.
struct ProjectImport {
    core::AssetId id;
    // Non-fatal findings of a fresh import (see ImportedModel::warnings); empty when the mesh was
    // already loaded.
    std::vector<std::string> warnings;
};

// Outcome of AssetManager::rescan_project.
struct RescanResult {
    // False when no project is open or Assets/ could not be read; the catalog is then unchanged.
    bool ok = false;
    // Human-readable cause when !ok; empty otherwise.
    std::string detail;
};

// A material kept resident by AssetManager (ADR-0021 section 8): the parsed file, the bindless
// indices its slots resolved to and the one material table slot that holds its parameters.
// Nothing here is ever serialized: the file holds texture asset ids only.
struct ResidentMaterial {
    ResidentMaterial(materials::MaterialTable& table, const MaterialAsset& material,
                     const materials::MaterialParams& params)
        : asset(material), instance(table, params) {
        texture_indices.fill(rhi::kInvalidBindlessIndex);
    }

    MaterialAsset asset;
    // Per slot: the bindless index of the resident texture, or rhi::kInvalidBindlessIndex for an
    // empty or unresolved slot (the shader then uses the slot's neutral value).
    std::array<std::uint32_t, kTextureSlotCount> texture_indices{};
    // The texture ids this material's file referenced that could not be resolved when it was made
    // resident: their slots stay empty. update_material accepts such an id again (an undo of an
    // edit that replaced or cleared the slot restores the file's own reference) instead of
    // refusing it like a texture the user newly picks that cannot be used.
    std::vector<core::AssetId> unresolved_textures;
    materials::MaterialInstance instance;
    // Changed since the file was read or last saved; AssetManager::save_material writes it.
    bool dirty = false;
};

// The one environment kept resident by AssetManager (ADR-0023 sections 2 and 8): the decoded
// float image, ready for the GPU build and the diffuse projection (0024:T003). Nothing here is
// ever serialized.
struct ResidentEnvironment {
    core::AssetId id;
    HdrImage image;
};

// Outcome of AssetManager::save_material.
struct SaveResult {
    bool saved = false;
    // The cause when `saved` is false.
    std::string detail;
};

// Outcome of a transient preview load (ADR-0022 section 3).
enum class PreviewStatus : std::uint8_t {
    Ready,    // usable until the PreviewScope ends
    Deferred, // the one-transient-load-per-frame budget is spent: nothing was attempted, ask again
              // after the next begin_preview_frame()
    Failed,   // the asset cannot be previewed; `detail` says why (reported once per asset)
};

// What PreviewScope::texture returns: the texture to show (colour role, sRGB).
struct PreviewTexture {
    PreviewStatus status = PreviewStatus::Failed;
    std::string detail;
    rhi::Texture texture{};
};

// What PreviewScope::material returns: the material table slot to draw with.
struct PreviewMaterial {
    PreviewStatus status = PreviewStatus::Failed;
    std::string detail;
    std::uint32_t material_index = rhi::kInvalidBindlessIndex;
    // The material's render state (ADR-0037 section 2, 0038:T001), so a preview draws a masked or
    // double-sided material like the scene does.
    bool alpha_masked = false;
    bool double_sided = false;
};

// What PreviewScope::mesh returns: the geometry and the model's node hierarchy (nullptr for a
// built-in or procedural mesh, which has none). The pointers stay valid until the scope ends (a
// resident asset: as long as the manager).
struct PreviewMesh {
    PreviewStatus status = PreviewStatus::Failed;
    std::string detail;
    const MeshAsset* mesh = nullptr;
    const std::vector<ModelNode>* nodes = nullptr;
};

class PreviewScope;

// One GPU texture exists per (asset, colour-space role) (ADR-0021 section 2). The resident cache
// and a PreviewScope key their textures the same way.
struct TextureKey {
    core::AssetId id;
    TextureRole role = TextureRole::Color;
    friend bool operator==(const TextureKey&, const TextureKey&) noexcept = default;
};
struct TextureKeyHash {
    std::size_t operator()(const TextureKey& key) const noexcept {
        return std::hash<core::AssetId>{}(key.id) ^
               (static_cast<std::size_t>(key.role) + 1) * 0x9E3779B97F4A7C15ULL;
    }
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
    [[nodiscard]] core::AssetId load_mesh(const std::filesystem::path& gltf_path);

    // Adopts an already-built MeshAsset (e.g. a procedurally-generated
    // mesh with no source file at all, such as the retired pbr_demo
    // sample's UV-sphere grid, T007's as-built note) under a freshly-minted AssetId, so
    // non-file-backed content can still be referenced via
    // world::MeshRenderer's AssetId-only field exactly like an imported
    // one. The id is SESSION-ONLY: it is never persisted and is not
    // resolvable after a relaunch. Content that scenes must reference
    // across launches uses register_builtin_mesh() instead.
    [[nodiscard]] core::AssetId register_procedural_mesh(MeshAsset asset);

    // Adopts an already-built MeshAsset under a caller-supplied, STABLE
    // id (ADR-0019 section 2: the editor cube's well-known id), so a
    // saved scene's reference resolves again after a relaunch without
    // any file. Throws std::invalid_argument if `id` is null or already
    // present in the cache (built-in ids are registered once, at
    // startup). The caller still owns the GPU buffers, exactly as for a
    // procedural mesh.
    void register_builtin_mesh(core::AssetId id, MeshAsset asset);

    // Opens `project`: stores it and rebuilds the derived catalog from
    // the `.meta.json` sidecars under its Assets/ folder (a rescan on
    // every call). Meshes already cached stay cached. Scan problems are
    // available through catalog().diagnostics(). Throws
    // std::runtime_error if Assets/ cannot be read.
    void open_project(Project project);

    // Rescans the open project's Assets/ folder and replaces the catalog with the result, so
    // files added or removed outside the editor appear (ADR-0022 section 1). Everything resident
    // (meshes, textures, materials) stays: the caches are keyed by id and never depend on the
    // catalog. Entries that vanished from disk stay resolvable only if already resident; the
    // catalog revision advances. Never throws: with no open project or an unreadable Assets/
    // folder the old catalog is kept and the cause is returned and logged once.
    [[nodiscard]] RescanResult rescan_project();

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
    [[nodiscard]] ResolveResult resolve(core::AssetId id);

    // The id of the catalog entry whose source is `relative_path`
    // (relative to the open project's Assets/ folder), or nullopt if
    // there is no open project or no such entry. Does not load.
    [[nodiscard]] std::optional<core::AssetId>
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

    // Registers the PNG or JPEG `source`, which must lie under the open project's Assets/ folder,
    // as a texture asset (ADR-0021 sections 1 and 9): the file is decoded first (a file that
    // cannot be decoded gets no sidecar), its sidecar (importer "texture_image", kind "texture")
    // is reused or written beside it and the catalog entry is added. The texture is not made
    // resident (resolve_texture does that when a material slot uses it). Registering the same
    // file again returns the same id. Throws std::runtime_error when no project is open,
    // `source` is outside Assets/, is not a decodable image, is a sidecar-identified asset of
    // another kind or its id is already used by another file; then nothing this call created
    // remains.
    [[nodiscard]] core::AssetId import_project_texture(const std::filesystem::path& source);

    // Registers the Radiance `.hdr` `source`, which must lie under the open project's Assets/
    // folder, as an environment asset (ADR-0023 sections 1 and 2): the file is decoded first (a
    // file that decode_hdr_image refuses gets no sidecar), its sidecar (importer
    // "environment_hdr", kind "environment") is reused or written beside it and the catalog entry
    // is added. The environment is not made resident (resolve_environment does that). Registering
    // the same file again returns the same id. Throws std::runtime_error when no project is open,
    // `source` is outside Assets/, is not a usable environment image, is a sidecar-identified
    // asset of another kind or its id is already used by another file; then nothing this call
    // created remains.
    [[nodiscard]] core::AssetId import_project_environment(const std::filesystem::path& source);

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
    [[nodiscard]] const MeshAsset* find(core::AssetId id) const noexcept;

    // The node hierarchy of an imported model (ADR-0019 section 3), retained
    // next to its mesh: small CPU data, no GPU. nullptr for an id that is not
    // loaded or has no source file (procedural/built-in meshes).
    [[nodiscard]] const std::vector<ModelNode>* find_nodes(core::AssetId id) const noexcept;

    // Makes the texture asset `id` resident in `role` (ADR-0021 sections 2 and 8): decodes the
    // PNG/JPEG and uploads it through Device::create_texture with a full mip chain, as sRGB for
    // TextureRole::Color and as linear data for TextureRole::Data. One GPU texture exists per
    // (id, role), so the same image used in both roles is two textures. A resident texture is
    // AlreadyLoaded.
    // WrongKind for an id that is not a texture; ImportFailed carries the decode failure or the
    // device refusal (the 1024-texture cap). A failed resolve caches nothing.
    [[nodiscard]] ResolveResult resolve_texture(core::AssetId id, TextureRole role);

    // The resident texture of (`id`, `role`), nullptr when it was not resolved. Never logs.
    [[nodiscard]] const rhi::Texture* find_texture(core::AssetId id,
                                                   TextureRole role) const noexcept;

    // Makes the material asset `id` resident: reads and validates the file (an invalid file is
    // ImportFailed with the specific cause and nothing is cached), takes one material table slot
    // (ImportFailed when the 256-material cap is exhausted) and resolves its textures. A texture
    // that cannot be resolved leaves its slot empty - the rest of the material is unaffected -
    // with one warning per texture id for the session (ADR-0021 section 6). WrongKind for an id
    // that is not a material.
    [[nodiscard]] ResolveResult resolve_material(core::AssetId id);

    // The resident material `id`, nullptr when it was not resolved. Never logs (the draw path
    // asks this every frame).
    [[nodiscard]] const ResidentMaterial* find_material(core::AssetId id) const noexcept;

    // Replaces a resident material's values and textures in place: the material table slot is
    // reused, the material is marked dirty when anything changed and nothing is written to disk.
    // Atomic: an invalid value or a changed texture that cannot be resolved (missing, wrong kind,
    // undecodable, cap exhausted) is ImportFailed/WrongKind/... with the cause and leaves the
    // material untouched. Textures a replaced slot used stay resident (no unload, KI-0010).
    // NotInCatalog when `id` is not resident.
    [[nodiscard]] ResolveResult update_material(core::AssetId id, const MaterialAsset& edited);

    [[nodiscard]] bool material_dirty(core::AssetId id) const noexcept;
    // Every resident material with unsaved changes, in catalog path order.
    [[nodiscard]] std::vector<core::AssetId> dirty_materials() const;
    // The resident materials whose values or textures update_material changed since the last
    // call (each id once, in first-change order), and forgets them. A host that caches something
    // derived from a material (the editor's thumbnails, ADR-0022 section 4) polls this once per
    // frame; a refused or no-op update is not reported.
    [[nodiscard]] std::vector<core::AssetId> take_updated_materials();

    // Writes a dirty resident material to its file (temporary file plus rename) and refreshes the
    // content hash of its sidecar; the identity is untouched. A material that is not dirty is a
    // successful no-op. On failure the dirty flag stays set. Texture files are never rewritten.
    [[nodiscard]] SaveResult save_material(core::AssetId id);

    // Creates a new material asset (ADR-0021 section 9, "New Material"): writes `material` to
    // `relative_path` (relative to the open project's Assets/ folder, no `..`, ending in
    // ".material.json", not existing yet), mints its sidecar (kind "material") and adds it to the
    // catalog. The material is not made resident (call resolve_material). Throws
    // std::runtime_error when no project is open, the path is unusable or exists, the material
    // is invalid or a file cannot be written; then no file this call created remains.
    [[nodiscard]] core::AssetId create_material_asset(const std::filesystem::path& relative_path,
                                                      const MaterialAsset& material);

    // Makes the environment asset `id` the resident environment (ADR-0023 section 2): decodes the
    // `.hdr` to float radiance (no GPU resource: the processed images are built by
    // scene_renderer::EnvironmentBuilder, 0024:T003). One environment is resident at a time: a
    // successful resolve of another id replaces it, a failed one leaves the current one untouched.
    // The resident id is AlreadyLoaded. WrongKind for an id that is not an environment,
    // SourceMissing for a vanished file and ImportFailed with the specific decode cause for a file
    // decode_hdr_image refuses.
    [[nodiscard]] ResolveResult resolve_environment(core::AssetId id);

    // The resident environment when it is `id`, else nullptr. Never logs.
    [[nodiscard]] const ResidentEnvironment* find_environment(core::AssetId id) const noexcept;

    // ---- Transient preview loads (0023:T002, ADR-0022 section 3) ----

    // The most transient asset loads one frame may start. A load is one asset: a texture, a
    // mesh, or a material together with every texture it needs that is not already resident.
    // Reusing a resident asset is not a load. The value is a hypothesis to be measured (0023:T005).
    static constexpr std::uint32_t kPreviewLoadsPerFrame = 1;

    // The slots a transient preview load never takes from the scene (0023:T005a,
    // ADR-0022 section 3): a preview load is refused (one warning per asset, the failure
    // placeholder) unless at least this many bindless texture slots, or material slots, stay free
    // afterwards; the resident path (scene loading, assignment) may use every slot. A material
    // preview needs a free material slot and, worst case, one free texture slot per texture slot
    // of the material. The values are hypotheses to be measured.
    static constexpr std::uint32_t kPreviewTextureReserve = 32;
    static constexpr std::uint32_t kPreviewMaterialReserve = 8;

    // Starts a new frame for the preview budget: the host calls this once per rendered frame.
    void begin_preview_frame() noexcept {
        preview_loads_this_frame_ = 0;
    }

    // The table every material of the project takes its slot from. The host adds its own materials
    // to it and gives its records to the renderer (scene_renderer::FrameInput::materials).
    [[nodiscard]] materials::MaterialTable& material_table() noexcept {
        return material_table_;
    }

    // Opens a scope that loads assets for a preview outside the resident caches and releases
    // them when it ends. Destroy every scope before the manager.
    [[nodiscard]] PreviewScope begin_preview();

    // Frees every resident texture (deferred through the device) and material slot. Destroy the
    // manager before the device.
    ~AssetManager();
    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;
    AssetManager(AssetManager&&) = delete;
    AssetManager& operator=(AssetManager&&) = delete;

private:
    friend class PreviewScope;

    // The result of making one asset's data without caching it: the shared decode and creation
    // code of the resident path (resolve*) and of PreviewScope. On a failure `result` carries the
    // status and cause and nothing was created or left behind.
    struct TextureLoad {
        ResolveResult result;
        rhi::Texture texture{};
    };
    struct ModelLoad {
        ResolveResult result;
        std::optional<ImportedModel> model;
    };
    struct MaterialLoad {
        ResolveResult result;
        std::optional<ResidentMaterial> material;
    };
    // Maps one slot of a material file to the bindless index its texture resolved to (or
    // rhi::kInvalidBindlessIndex for an empty or unusable slot).
    using SlotTextureResolver = std::function<std::uint32_t(TextureSlot, core::AssetId)>;

    // Decodes the texture asset `id` and uploads it in `role`.
    [[nodiscard]] TextureLoad load_texture(core::AssetId id, TextureRole role);
    // Decodes the environment asset `id` (or reuses the resident one) and uploads its tone-mapped
    // 128 x 128 RGBA8 thumbnail as an sRGB texture without mips.
    [[nodiscard]] TextureLoad load_environment_thumbnail(core::AssetId id);
    // Imports the model asset `id`.
    [[nodiscard]] ModelLoad load_model(core::AssetId id);
    // Reads the material asset `id`, takes its table slot and fills its slots through `resolver`.
    [[nodiscard]] MaterialLoad load_material(core::AssetId id, const SlotTextureResolver& resolver);
    // Logs the first failure to preview `id` and no later one until it previews successfully.
    void report_preview_failure(core::AssetId id, std::string_view detail);
    // Logs one warning per texture id that cannot be used inside a material.
    void report_unusable_texture(core::AssetId material, TextureSlot slot, core::AssetId texture,
                                 std::string_view detail);

    // Caches an imported model's mesh and nodes under `id`.
    void adopt_import(core::AssetId id, ImportedModel model);
    // Finds the source file of a catalog entry of `kind`; on failure returns the ResolveResult
    // to hand back and leaves `source` untouched.
    [[nodiscard]] std::optional<ResolveResult> locate(core::AssetId id, AssetKind kind,
                                                      std::filesystem::path& source) const;
    // Resolves the texture of `slot` for a material and returns its bindless index, or
    // rhi::kInvalidBindlessIndex (logging one warning per texture id) when it cannot be resolved.
    [[nodiscard]] std::uint32_t slot_texture_index(core::AssetId material, TextureSlot slot,
                                                   core::AssetId texture);

    rhi::Device& device_;
    materials::MaterialTable material_table_; // before every material that holds a slot of it
    std::unordered_map<core::AssetId, MeshAsset> cache_;
    std::unordered_map<core::AssetId, std::vector<ModelNode>> nodes_;
    std::unordered_map<TextureKey, rhi::Texture, TextureKeyHash> textures_;
    std::unordered_map<core::AssetId, ResidentMaterial> materials_;
    std::optional<ResidentEnvironment> environment_;
    // Texture ids already reported as unusable inside a material (one warning per id).
    std::unordered_set<core::AssetId> reported_textures_;
    // Assets whose last preview failed and was reported (one diagnostic per asset).
    std::unordered_set<core::AssetId> reported_previews_;
    // Resident materials changed by update_material and not yet taken.
    std::vector<core::AssetId> updated_materials_;
    std::uint32_t preview_loads_this_frame_ = 0;
    std::optional<Project> project_;
    AssetCatalog catalog_;
};

// Loads assets for previews (ADR-0022 section 3, ADR-0021 section 8 revisited): transient copies
// that never enter AssetManager's resident caches, so a browse over hundreds of assets cannot
// exhaust the 1024-texture and 256-material capacities the scene needs. An asset that is
// already resident (a placed mesh, an assigned material, a texture one uses) is reused, never
// loaded again. The decode and creation code is the resident path's own.
//
// Lifetime: everything this scope loaded is released when it ends. A material slot is free at once
// (a recorded frame has its own copy of the records). Textures and buffers go through the device's
// deferred deletion: a texture slot returns to its pool only after the frames in flight that may
// read it have finished, and counts against the capacity until then. The scope must therefore
// outlive the recording of every frame that draws with it and may end right after
// Device::render_frame returns. An asset that cannot be previewed (a missing or invalid file, a
// refused device allocation, a full capacity) is returned as Failed, never thrown, and leaves
// the caches and the device's slots as they were; only std::bad_alloc of the host propagates.
// A scope must not be used after it was moved from.
class PreviewScope {
public:
    ~PreviewScope();
    PreviewScope(const PreviewScope&) = delete;
    PreviewScope& operator=(const PreviewScope&) = delete;
    PreviewScope(PreviewScope&& other) noexcept;
    PreviewScope& operator=(PreviewScope&&) = delete;

    // The texture asset `id` as an sRGB colour texture.
    [[nodiscard]] PreviewTexture texture(core::AssetId id);
    // The material asset `id`: the table slot holding its factors and its (transient or
    // resident) bindless texture indices. A texture the material cannot use leaves its slot
    // empty with one warning per texture id, exactly as for a resident material.
    [[nodiscard]] PreviewMaterial material(core::AssetId id);
    // The mesh asset `id`: its buffers and node hierarchy.
    [[nodiscard]] PreviewMesh mesh(core::AssetId id);
    // The environment asset `id` as a small CPU-tone-mapped RGBA8 texture (ADR-0023 section 2),
    // one transient texture under the same reserve and per-frame budget as texture().
    [[nodiscard]] PreviewTexture environment(core::AssetId id);

private:
    friend class AssetManager;
    explicit PreviewScope(AssetManager& manager) noexcept : manager_(&manager) {}

    struct TransientMesh {
        MeshAsset mesh;
        std::vector<ModelNode> nodes;
    };

    // True when this frame may start another transient load (and counts it).
    [[nodiscard]] bool take_load_budget() noexcept;
    // The bindless index of the texture of one material slot, loading it transiently when it is
    // not resident.
    [[nodiscard]] std::uint32_t slot_texture_index(core::AssetId material, TextureSlot slot,
                                                   core::AssetId texture);
    void release() noexcept;

    AssetManager* manager_;
    std::unordered_map<TextureKey, rhi::Texture, TextureKeyHash> textures_;
    std::unordered_map<core::AssetId, ResidentMaterial> materials_;
    std::unordered_map<core::AssetId, TransientMesh> meshes_;
};

} // namespace aurore::assets
