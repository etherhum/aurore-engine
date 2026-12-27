#pragma once

#include <aurore/assets/asset_database.hpp>
#include <aurore/residency/residency_manager.hpp>

#include <optional>
#include <unordered_map>

namespace aurore::editor {

struct ResidentEnvironment {
    core::AssetId id;
    assets::HdrImage image;
};

// The editor holds the handles needed by the current scene. Both services outlive them.
class SceneAssets {
public:
    SceneAssets(assets::AssetDatabase& db, residency::ResidencyManager& gpu)
        : database(db), residency(gpu) {}

    assets::AssetDatabase& database;
    residency::ResidencyManager& residency;

    SceneAssets(const SceneAssets&) = delete;
    SceneAssets& operator=(const SceneAssets&) = delete;

    // Around the loading of a new scene: end_scene drops every asset not asked for since
    // begin_scene, except built-in meshes and unsaved materials. Skip end_scene when the scene
    // could not be loaded.
    void begin_scene() noexcept {
        ++scene_;
    }
    void end_scene();

    // The stream_* calls complete their load before they return, so frames do not depend on
    // timing (a recorded scenario).
    void set_blocking(bool blocking) noexcept {
        blocking_ = blocking;
    }

    // ---- Loads that do not hold the frame: the upload follows in update() ----

    // The outcome of reading the file. The mesh is found, and the material's textures are used,
    // once they are uploaded.
    [[nodiscard]] assets::ResolveResult stream(core::AssetId id);
    // The same for the model of a plant, whose simplified versions follow later or, when this
    // machine has kept them, with the mesh.
    [[nodiscard]] assets::ResolveResult stream_plant(core::AssetId id);
    // Asks for the simplified versions of a mesh that is already held; nothing for another.
    void simplify(core::AssetId id);
    [[nodiscard]] assets::ResolveResult stream_material(core::AssetId id);
    // The bindless index of the texture, or rhi::kInvalidBindlessIndex while it loads and when it
    // cannot be used (logged once). Ask every frame that draws it.
    [[nodiscard]] std::uint32_t stream_texture(core::AssetId id, assets::TextureRole role);

    // ---- Loads that are complete when they return ----

    // Mints/reads `gltf_path`'s sidecar (T004), imports it via
    // import_gltf_mesh() (T005) if this AssetId isn't already cached,
    // and returns the AssetId either way. A second call with the same
    // path returns the same AssetId without re-importing/re-uploading
    // (R3).
    [[nodiscard]] core::AssetId load_mesh(const std::filesystem::path& gltf_path);

    // Adopts an already-built assets::MeshAsset (e.g. a procedurally-generated
    // mesh with no source file at all, such as the retired pbr_demo
    // sample's UV-sphere grid, T007's as-built note) under a freshly-minted AssetId, so
    // non-file-backed content can still be referenced via
    // world::MeshRenderer's AssetId-only field exactly like an imported
    // one. The id is SESSION-ONLY: it is never persisted and is not
    // resolvable after a relaunch. Content that scenes must reference
    // across launches uses register_builtin_mesh() instead.
    [[nodiscard]] core::AssetId register_procedural_mesh(assets::MeshAsset asset);

    // Adopts an already-built assets::MeshAsset under a caller-supplied, STABLE
    // id (ADR-0019 section 2: the editor cube's well-known id), so a
    // saved scene's reference resolves again after a relaunch without
    // any file. Throws std::invalid_argument if `id` is null or already
    // present in the cache (built-in ids are registered once, at
    // startup). The caller still owns the GPU buffers, exactly as for a
    // procedural mesh.
    void register_builtin_mesh(core::AssetId id, assets::MeshAsset asset);

    // Rescans the open project's Assets/ folder and replaces the catalog with the result, so
    // files added or removed outside the editor appear (ADR-0022 section 1). Assets in use stay
    // whatever the catalog says; the others are read again when asked for, and a texture that
    // could not be streamed is tried again. The catalog revision advances. Never throws: with no
    // open project or an unreadable Assets/ folder the old catalog is kept and the cause is
    // returned and logged once.
    [[nodiscard]] assets::RescanResult rescan_project();

    // Makes `id` loadable: a cached id is AlreadyLoaded; otherwise the
    // catalog maps it to a source file under the open project's
    // Assets/ folder, which is imported and cached. Never throws for a
    // bad asset - the outcome and cause are returned (ADR-0019 section
    // 6); the caller keeps the referencing entity untouched either way.
    // Resolution never substitutes a different mesh.
    [[nodiscard]] assets::ResolveResult resolve(core::AssetId id);

    // Imports the glTF file `source`, which must lie under the open project's Assets/ folder
    // (ADR-0019 section 5, steps 3-5): reuses its sidecar or writes a new one beside it, imports
    // and caches the model unless its id is already cached, and adds the file to the catalog. An
    // id the catalog already maps to a different file is refused. Throws std::runtime_error (an
    // ImportError for a refused file) when no project is open, `source` is outside Assets/, the
    // id is ambiguous or the import fails; then nothing stays cached and a sidecar this call
    // created is removed again. The GPU buffers of a successful import belong to the manager's
    // cache like any other loaded mesh.
    [[nodiscard]] assets::ProjectImport import_project_mesh(const std::filesystem::path& source);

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
    [[nodiscard]] const assets::MeshAsset* find(core::AssetId id) const noexcept;

    // The node hierarchy of an imported model (ADR-0019 section 3), retained
    // next to its mesh: small CPU data, no GPU. nullptr for an id that is not
    // loaded or has no source file (procedural/built-in meshes).
    [[nodiscard]] const std::vector<assets::ModelNode>* find_nodes(core::AssetId id) const noexcept;

    // The skeleton and the clips of a skinned model (ADR-0057): small CPU data beside its mesh.
    // Both null for an id that is not loaded or not skinned.
    struct Animation {
        const animation::Skeleton* skeleton = nullptr;
        const std::vector<animation::Clip>* clips = nullptr;
    };
    [[nodiscard]] Animation find_animation(core::AssetId id) const noexcept;

    // Makes the texture asset `id` resident in `role` (ADR-0021 sections 2 and 8): decodes the
    // PNG/JPEG and uploads it through Device::create_texture with a full mip chain, as sRGB for
    // assets::TextureRole::Color and as linear data for assets::TextureRole::Data. One GPU texture
    // exists per (id, role), so the same image used in both roles is two textures. A resident
    // texture is AlreadyLoaded. WrongKind for an id that is not a texture; ImportFailed carries the
    // decode failure or the device refusal (an exhausted texture capacity). A failed resolve caches
    // nothing.
    [[nodiscard]] assets::ResolveResult resolve_texture(core::AssetId id, assets::TextureRole role);

    // The resident texture of (`id`, `role`), nullptr when it was not resolved. Never logs.
    [[nodiscard]] const rhi::Texture* find_texture(core::AssetId id,
                                                   assets::TextureRole role) const noexcept;

    // Makes the material asset `id` resident: reads and validates the file (an invalid file is
    // ImportFailed with the specific cause and nothing is cached), takes one material table slot
    // (ImportFailed when the material table is full) and resolves its textures. A texture
    // that cannot be resolved leaves its slot empty - the rest of the material is unaffected -
    // with one warning per texture id for the session (ADR-0021 section 6). WrongKind for an id
    // that is not a material.
    [[nodiscard]] assets::ResolveResult resolve_material(core::AssetId id);

    // The resident material `id`, nullptr when it was not resolved. Never logs (the draw path
    // asks this every frame).
    [[nodiscard]] const residency::ResidentMaterial* find_material(core::AssetId id) const noexcept;

    [[nodiscard]] bool material_dirty(core::AssetId id) const noexcept;
    // Every resident material with unsaved changes, in catalog path order.
    [[nodiscard]] std::vector<core::AssetId> dirty_materials() const;

    // Writes a dirty resident material to its file (temporary file plus rename) and refreshes the
    // content hash of its sidecar; the identity is untouched. A material that is not dirty is a
    // successful no-op. On failure the dirty flag stays set. Texture files are never rewritten.
    [[nodiscard]] assets::SaveResult save_material(core::AssetId id);

    // Makes the environment asset `id` the resident environment (ADR-0023 section 2): decodes the
    // `.hdr` to float radiance (no GPU resource: the processed images are built by
    // scene_renderer::EnvironmentBuilder, 0024:T003). One environment is resident at a time: a
    // successful resolve of another id replaces it, a failed one leaves the current one untouched.
    // The resident id is AlreadyLoaded. WrongKind for an id that is not an environment,
    // SourceMissing for a vanished file and ImportFailed with the specific decode cause for a file
    // decode_hdr_image refuses.
    [[nodiscard]] assets::ResolveResult resolve_environment(core::AssetId id);

    // The resident environment when it is `id`, else nullptr. Never logs.
    [[nodiscard]] const ResidentEnvironment* find_environment(core::AssetId id) const noexcept;

private:
    template <typename T> struct Held {
        residency::Handle<T> handle;
        std::uint64_t scene = 0; // the last scene that asked for it
        bool builtin = false;    // a mesh without a source file
        bool reported = false;   // a failed texture, logged once
    };
    struct TextureKey {
        core::AssetId id;
        assets::TextureRole role = assets::TextureRole::Color;
        friend bool operator==(const TextureKey&, const TextureKey&) noexcept = default;
    };
    struct TextureKeyHash {
        std::size_t operator()(const TextureKey& key) const noexcept {
            return std::hash<core::AssetId>{}(key.id) ^
                   (static_cast<std::size_t>(key.role) + 1) * 0x9E3779B97F4A7C15ULL;
        }
    };
    using Meshes = std::unordered_map<core::AssetId, Held<residency::MeshResource>>;
    using Materials = std::unordered_map<core::AssetId, Held<residency::MaterialResource>>;
    using Textures =
        std::unordered_map<TextureKey, Held<residency::TextureResource>, TextureKeyHash>;

    // Holds what `request` returns under `key`, or only marks what is already held as used by this
    // scene. `settle` waits for as much of the load as the caller needs. A failure is not held.
    template <typename Map, typename Request, typename Settle>
    assets::ResolveResult hold(Map& map, const typename Map::key_type& key, Request&& request,
                               Settle&& settle);

    Meshes meshes_;
    Materials materials_;
    Textures textures_;
    std::optional<ResidentEnvironment> environment_;
    std::uint64_t scene_ = 0;
    bool blocking_ = false;
};

} // namespace aurore::editor
