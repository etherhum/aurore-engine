#pragma once

// engine/residency - GPU assets under a budget (ADR-0045 Decision 4, 0046:T005). A request returns
// a reference-counted handle at once. The asset is read and decoded on the job pool, uploaded in
// slices by update() under a per-frame byte budget, and kept after its last handle goes until the
// space is needed: then the least recently used asset nobody references is evicted. Asking for an
// evicted asset loads it again.

#include <aurore/assets/asset_database.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/core/jobs/job_system.hpp>
#include <aurore/materials/material_instance.hpp>
#include <aurore/residency/mesh_asset.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/device.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace aurore::residency {

// The GPU format of a texture asset in `role`.
[[nodiscard]] constexpr rhi::Format format_of(assets::TextureRole role) noexcept {
    return role == assets::TextureRole::Color ? rhi::Format::R8G8B8A8_SRGB
                                              : rhi::Format::R8G8B8A8_UNORM;
}

struct Budget {
    // Device memory of textures and meshes. Assets a scene references may exceed it (one warning);
    // a preview may not.
    std::uint64_t memory_bytes = std::uint64_t{3} << 30U;
    // Bindless texture slots, under the same rule; the device's own table is the hard limit.
    std::uint32_t texture_slots = 8192;
    // What one update() may hand to the device. Never exceeded; raised to kMinUploadBytes.
    std::uint64_t upload_bytes_per_frame = std::uint64_t{8} << 20U;

    friend bool operator==(const Budget&, const Budget&) = default;
};

// One row of the largest texture, the smallest slice an upload can make.
inline constexpr std::uint64_t kMinUploadBytes = std::uint64_t{assets::kMaxImageExtent} * 4;

enum class State : std::uint8_t {
    Requested, // waiting for its turn
    Loading,   // being decoded or uploaded
    Resident,
    Failed, // failure() says why; asking again tries again
};

// A preview never takes the space a scene may need: it fails where a scene asset goes over the
// budget, and it leaves the reserves below free.
enum class Priority : std::uint8_t { Scene, Preview };

// Slots a preview leaves free for the scene (ADR-0022 section 3).
inline constexpr std::uint32_t kPreviewTextureReserve = 32;
inline constexpr std::uint32_t kPreviewMaterialReserve = 8;

// What the manager knows about one asset. Reached through a Handle.
struct Resource {
    core::AssetId id;
    State state = State::Requested;
    assets::ResolveResult failure; // set when Failed
    std::uint64_t bytes = 0;       // device memory, 0 for what the manager does not own
    // Handles that exist, and the order of the last release among all resources.
    std::uint32_t references = 0;
    std::uint64_t released_at = 0;

    [[nodiscard]] static std::uint64_t next_release() noexcept;
};

// A counted reference: while one exists the asset is not evicted. Main thread only. May outlive
// the manager, whose destructor turns every asset it still holds into a Failed one.
template <typename T> class Handle {
public:
    Handle() = default;
    Handle(const Handle& other) noexcept : Handle(other.resource_) {}
    Handle(Handle&& other) noexcept : resource_(std::move(other.resource_)) {}
    Handle& operator=(Handle other) noexcept {
        resource_.swap(other.resource_);
        return *this;
    }
    ~Handle() {
        if (resource_ != nullptr && --resource_->references == 0) {
            resource_->released_at = Resource::next_release();
        }
    }

    [[nodiscard]] explicit operator bool() const noexcept {
        return resource_ != nullptr;
    }
    // The state and failure of a non-empty handle.
    [[nodiscard]] State state() const noexcept {
        return resource_->state;
    }
    [[nodiscard]] const assets::ResolveResult& failure() const noexcept {
        return resource_->failure;
    }
    // The asset once it is resident, else nullptr (also for an empty handle). Stays valid while
    // the handle and the manager exist.
    [[nodiscard]] const T* get() const noexcept {
        return resource_ != nullptr && resource_->state == State::Resident ? resource_.get()
                                                                           : nullptr;
    }

private:
    friend class ResidencyManager;
    explicit Handle(std::shared_ptr<T> resource) noexcept : resource_(std::move(resource)) {
        if (resource_ != nullptr) {
            ++resource_->references;
        }
    }

    std::shared_ptr<T> resource_;
};

struct TextureResource : Resource {
    assets::TextureRole role = assets::TextureRole::Color;
    bool generate_mips = true;
    // Failed because a preview found no room, not because of the asset.
    bool refused_room = false;
    rhi::Texture texture{};
};
using TextureHandle = Handle<TextureResource>;

// The simplified versions of a plant's mesh (ADR-0053).
enum class Simplified : std::uint8_t {
    Unwanted,
    Wanted, // the original draws until they arrive
    Ready,  // `mesh.versions` has them; it is empty when there are none to make
};

struct MeshResource : Resource {
    assets::MeshAsset mesh;
    // Empty for a mesh without a source file.
    std::vector<assets::ModelNode> nodes;
    bool has_nodes = false;
    // Of a skinned model; without joints otherwise.
    animation::Skeleton skeleton;
    std::vector<animation::Clip> clips;
    bool owned = true; // false for adopt_mesh
    Simplified simplified = Simplified::Unwanted;
};
using MeshHandle = Handle<MeshResource>;

// The parsed file, the bindless indices its slots resolved to and the material table slot that
// holds its parameters (ADR-0021 section 8). Never serialized: the file holds texture ids only.
struct ResidentMaterial {
    ResidentMaterial(materials::MaterialTable& table, const assets::MaterialAsset& material);

    assets::MaterialAsset asset;
    // Per slot: the index of the resident texture, or rhi::kInvalidBindlessIndex for an empty,
    // failed or still loading one (the shader then uses the slot's neutral value).
    std::array<std::uint32_t, assets::kTextureSlotCount> texture_indices{};
    // The texture ids the file referenced that could not be loaded. update_material accepts such
    // an id again (an undo restores the file's own reference) instead of refusing it like a
    // texture the user newly picks that cannot be used.
    std::vector<core::AssetId> unresolved_textures;
    materials::MaterialInstance instance;
    // Differs from its file. A dirty material is never evicted.
    bool dirty = false;
    assets::MaterialAsset saved; // what the file holds, while dirty
};

// Resident as soon as its file is read: it draws with neutral values until its textures arrive.
struct MaterialResource : Resource {
    std::optional<ResidentMaterial> material;
    std::array<TextureHandle, assets::kTextureSlotCount> textures;
    // False while a texture is still loading.
    bool complete = false;
    Priority priority = Priority::Scene;
};
using MaterialHandle = Handle<MaterialResource>;

struct Stats {
    std::uint64_t resident_bytes = 0;
    std::uint32_t textures = 0; // bindless slots in use by assets, loading ones included
    std::uint32_t meshes = 0;
    std::uint32_t materials = 0;
    std::uint32_t loading = 0;     // assets requested but not finished
    std::uint32_t simplifying = 0; // resident plants whose simplified versions are on their way
    std::uint64_t evictions = 0;
    std::uint64_t uploaded_bytes = 0;      // by the last update()
    std::uint64_t peak_uploaded_bytes = 0; // the most by any update() since set_budget
};

// Main thread only; the decode jobs share no state with it. Destroy it before the device and the
// database. The pool must outlive it.
class ResidencyManager {
public:
    ResidencyManager(rhi::Device& device, assets::AssetDatabase& database, core::jobs::Pool& pool);
    // Releases every GPU object it owns (deferred through the device).
    ~ResidencyManager();
    ResidencyManager(const ResidencyManager&) = delete;
    ResidencyManager& operator=(const ResidencyManager&) = delete;
    ResidencyManager(ResidencyManager&&) = delete;
    ResidencyManager& operator=(ResidencyManager&&) = delete;

    // A smaller budget evicts at the next update().
    void set_budget(const Budget& budget) noexcept;
    [[nodiscard]] const Budget& budget() const noexcept {
        return budget_;
    }
    [[nodiscard]] Stats stats() const noexcept;

    // Where the simplified versions of plants are kept between sessions, before the first request.
    // Empty, the default: they are made again each time.
    void set_plant_cache(std::filesystem::path folder);

    // ---- Requests ----
    // Each returns the asset's existing handle or starts a load. A scene request raises the
    // priority of a load a preview started. An id that cannot be located is Failed at once.

    // One GPU texture exists per (id, role), with a full mip chain (ADR-0021 section 2).
    [[nodiscard]] TextureHandle request_texture(core::AssetId id, assets::TextureRole role,
                                                Priority priority = Priority::Scene);
    // A 128 x 128 tone-mapped image of an environment asset (ADR-0023 section 2).
    [[nodiscard]] TextureHandle request_environment_thumbnail(core::AssetId id, Priority priority);
    [[nodiscard]] MeshHandle request_mesh(core::AssetId id, Priority priority = Priority::Scene);
    [[nodiscard]] MaterialHandle request_material(core::AssetId id,
                                                  Priority priority = Priority::Scene);

    // Asks for the simplified versions of a mesh too (a plant). Cheap to repeat. Versions that this
    // machine has kept arrive with the mesh when this is called right after request_mesh. The
    // others are made on the pool once the scene is loaded; then the mesh's buffers are replaced,
    // in an update(). A failure leaves the original.
    void request_versions(const MeshHandle& mesh);

    // What is resident now, an empty handle otherwise. Never loads or logs.
    [[nodiscard]] TextureHandle find_texture(core::AssetId id, assets::TextureRole role) const;
    [[nodiscard]] MeshHandle find_mesh(core::AssetId id) const;
    [[nodiscard]] MaterialHandle find_material(core::AssetId id) const;

    // Once per frame, before anything reads the material table: uploads up to the frame's budget,
    // starts decodes, gives materials the textures that arrived and evicts what is over budget.
    void update();

    // Completes one asset before returning, whatever the upload budget (a material with its
    // textures). For an explicit user action that needs the result; it may block on the decode.
    // Only the named asset is completed; other loads go on in update().
    void finish(const TextureHandle& texture);
    void finish(const MeshHandle& mesh);
    void finish(const MaterialHandle& material);
    // Completes a mesh and the simplified versions asked for.
    void finish_versions(const MeshHandle& mesh);
    // Waits until the file is read, so a missing or bad one is Failed now; the upload, and the
    // textures of a material, still go through update() and its budget.
    void wait_decoded(const MeshHandle& mesh);
    void wait_decoded(const MaterialHandle& material);

    // ---- Content without a load ----

    // Makes a mesh whose buffers the caller owns findable under `id`; they are never released
    // here. Throws std::invalid_argument when the id is already known.
    [[nodiscard]] MeshHandle adopt_mesh(core::AssetId id, assets::MeshAsset mesh);
    // Uploads an already decoded model at once. Throws the device's exception, leaving nothing.
    // A mesh of `id` that is referenced is returned unchanged.
    [[nodiscard]] MeshHandle insert_mesh(core::AssetId id, assets::ImportedModel model);

    // Evicts everything nobody references, so the next request reads the files again (the project
    // or its files changed).
    void evict_unreferenced();

    // ---- Material edits (ADR-0021 section 9) ----

    // Replaces a resident material's values and textures in its table slot. It is dirty then,
    // unless the values are those of its file again (an undo).
    // Atomic: an invalid value or a changed texture that cannot be loaded returns the cause and
    // leaves the material untouched. Changed textures are finished before it returns.
    // NotInCatalog when `id` is not resident.
    [[nodiscard]] assets::ResolveResult update_material(core::AssetId id,
                                                        const assets::MaterialAsset& edited);
    // The material was written to its file.
    void mark_saved(core::AssetId id) noexcept;
    // In no particular order.
    [[nodiscard]] std::vector<core::AssetId> dirty_materials() const;
    // The materials update_material changed since the last call, each once in first-change order.
    [[nodiscard]] std::vector<core::AssetId> take_updated_materials();

    // The table every material takes its slot from. The host adds its own materials to it and
    // gives its records to the renderer (scene_renderer::FrameInput::materials).
    [[nodiscard]] materials::MaterialTable& material_table() noexcept {
        return material_table_;
    }

private:
    struct Decode;
    struct Pending;
    struct VersionLoad;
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
    enum class Progress : std::uint8_t { Done, OutOfBudget, NoSlotYet };
    enum class Need : std::uint8_t { Memory, TextureSlot, MaterialSlot };
    using PendingList = std::list<Pending>;
    // Reads and decodes one source on any thread.
    using Work = std::function<void(Decode&)>;

    [[nodiscard]] TextureHandle request(const TextureKey& key, assets::AssetKind kind,
                                        Priority priority);
    // Locates the source and queues its decode, or fails the resource. False when it failed.
    template <typename T>
    bool enqueue(const std::shared_ptr<T>& resource, assets::AssetKind kind, Priority priority);
    void start(Pending& pending);
    void raise(const Resource& resource) noexcept;
    // Waits for the decode of a load, then uploads at most `budget` bytes of it.
    void settle(const Resource& resource, std::uint64_t budget);

    // Moves a decoded asset towards residency, uploading at most `budget` bytes and subtracting
    // what it used. `may_wait`: a slot the device is about to free is worth waiting for.
    Progress advance(Pending& pending, std::uint64_t& budget, bool may_wait);
    Progress begin_texture(Pending& pending, TextureResource& texture, bool may_wait);
    Progress advance_texture(Pending& pending, TextureResource& texture, std::uint64_t& budget,
                             bool may_wait);
    Progress advance_mesh(Pending& pending, MeshResource& mesh, std::uint64_t& budget);
    // Queues what a resident mesh still misses of request_versions.
    void queue_versions(const std::shared_ptr<MeshResource>& mesh);
    void start(VersionLoad& load);
    // Goes on with the version loads, with what is left of the frame's budget.
    void update_versions(std::uint64_t& budget);
    // Once made: uploads at most `budget` bytes, then replaces the buffers of the mesh.
    Progress advance_versions(VersionLoad& load, std::uint64_t& budget);
    // Ends a load without its result.
    void drop_versions(VersionLoad& load) noexcept;
    Progress create_material(const Pending& pending,
                             const std::shared_ptr<MaterialResource>& material);

    // Releases what the resource holds and forgets it; its handles see the failure.
    template <typename T> Progress fail(T& resource, assets::ResolveResult failure);
    // Forgets a load nobody waits for any more.
    void abandon(Pending& pending);
    void forget(const TextureResource& texture) noexcept;
    void forget(const MeshResource& mesh) noexcept;
    void forget(const MaterialResource& material) noexcept;
    void release(TextureResource& texture) noexcept;
    void release(MeshResource& mesh) noexcept;
    void release(MaterialResource& material) noexcept;

    // Evicts until `bytes` and `slots` more fit. False when they still do not.
    bool make_room(std::uint64_t bytes, std::uint32_t slots);
    // Evicts the least recently used unreferenced asset that gives back what is needed.
    bool evict_one(Need need);

    // Writes the record of a material from its textures and updates `complete`.
    void refresh(const std::shared_ptr<MaterialResource>& material);
    void report_unusable_texture(core::AssetId material, assets::TextureSlot slot,
                                 core::AssetId texture, std::string_view detail);

    rhi::Device& device_;
    assets::AssetDatabase& database_;
    core::jobs::Pool& pool_;
    Budget budget_;
    Stats stats_;                             // counters; the sizes are read from the maps
    materials::MaterialTable material_table_; // before every material that holds a slot of it
    std::unordered_map<TextureKey, std::shared_ptr<TextureResource>, TextureKeyHash> textures_;
    std::unordered_map<core::AssetId, std::shared_ptr<MeshResource>> meshes_;
    std::unordered_map<core::AssetId, std::shared_ptr<MaterialResource>> materials_;
    PendingList pending_; // in request order
    std::list<VersionLoad> version_loads_;
    std::filesystem::path plant_cache_;
    std::uint32_t texture_slots_ = 0;
    // Resident materials some of whose textures are still loading.
    std::vector<std::shared_ptr<MaterialResource>> incomplete_;
    // The frame of each texture destroyed lately: its slot is free a few frames later.
    std::vector<std::uint64_t> retiring_slots_;
    std::uint64_t frame_ = 0;
    bool over_budget_reported_ = false;
    std::unordered_set<core::AssetId> reported_textures_;
    std::vector<core::AssetId> updated_materials_;
};

} // namespace aurore::residency
