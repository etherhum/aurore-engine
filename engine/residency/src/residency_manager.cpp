#include "aurore/residency/residency_manager.hpp"

#include <aurore/assets/plant_version_cache.hpp>
#include <aurore/assets/plant_versions.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <algorithm>
#include <atomic>
#include <exception>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <variant>

namespace aurore::residency {

using assets::kTextureSlotCount;
using assets::ResolveResult;
using assets::ResolveStatus;
using assets::TextureSlot;

namespace {

// Every image the asset database decodes fits a GPU texture.
static_assert(assets::kMaxImageExtent <= rhi::kMaxTextureExtent);

// Loads between the start of their decode and their last uploaded byte: bounds the decoded data
// held in memory and leaves workers to the physics.
constexpr std::size_t kMaxLoadsInFlight = 4;

// The edge of an environment's browser thumbnail: the preview image size of the Assets window.
constexpr std::uint32_t kEnvironmentThumbnailEdge = 128;

constexpr std::uint64_t kNoLimit = std::numeric_limits<std::uint64_t>::max();

using SlotIndices = std::array<std::uint32_t, kTextureSlotCount>;

// The device-side parameters of a material (ADR-0021 section 4): the factors of the file and the
// bindless index of each slot (rhi::kInvalidBindlessIndex: the shader uses the neutral value).
materials::MaterialParams params_for(const assets::MaterialAsset& material,
                                     const SlotIndices& texture_indices) {
    const auto index_of = [&](TextureSlot slot) {
        return texture_indices[static_cast<std::size_t>(slot)];
    };
    materials::MaterialParams params;
    for (std::size_t i = 0; i < material.base_color_factor.size(); ++i) {
        params.albedo[i] = material.base_color_factor[i];
    }
    params.roughness = material.roughness_factor;
    params.metallic = material.metallic_factor;
    params.normal_scale = material.normal_scale;
    params.occlusion_strength = material.occlusion_strength;
    params.base_color_texture = index_of(TextureSlot::BaseColor);
    params.normal_texture = index_of(TextureSlot::Normal);
    params.roughness_texture = index_of(TextureSlot::Roughness);
    params.metallic_texture = index_of(TextureSlot::Metallic);
    params.occlusion_texture = index_of(TextureSlot::Occlusion);
    // The foliage fields (ADR-0037 section 2): the flags select the shader paths, the cutoff and
    // the translucency weight are read only under their flag.
    params.flags = 0;
    if (material.alpha_mode == assets::AlphaMode::Mask) {
        params.flags |= materials::kMaterialFlagAlphaMask;
    }
    if (material.double_sided) {
        params.flags |= materials::kMaterialFlagDoubleSided;
    }
    if (material.translucency > 0.0F) {
        params.flags |= materials::kMaterialFlagTranslucency;
    }
    params.alpha_cutoff = material.alpha_cutoff;
    params.translucency = material.translucency;
    return params;
}

SlotIndices empty_slots() noexcept {
    SlotIndices indices;
    indices.fill(rhi::kInvalidBindlessIndex);
    return indices;
}

// RGBA8 texels of every level.
std::uint64_t texture_bytes(const rhi::TextureDesc& desc) noexcept {
    std::uint64_t texels = 0;
    for (std::uint32_t level = 0; level < rhi::texture_mip_levels(desc); ++level) {
        texels +=
            std::uint64_t{std::max(1U, desc.width >> level)} * std::max(1U, desc.height >> level);
    }
    return texels * 4;
}

assets::LoadResult<assets::DecodedImage>
read_environment_thumbnail(const std::filesystem::path& source) {
    return assets::read_environment(source).transform([](const assets::HdrImage& image) {
        return assets::DecodedImage{
            .width = kEnvironmentThumbnailEdge,
            .height = kEnvironmentThumbnailEdge,
            .rgba8 = assets::environment_thumbnail_rgba8(image, kEnvironmentThumbnailEdge)};
    });
}

ResolveResult import_failed(std::string detail) {
    return {.status = ResolveStatus::ImportFailed, .detail = std::move(detail)};
}

// On a worker: the simplified versions of `mesh` from this machine's cache.
std::optional<assets::PlantVersions> kept_versions(const std::filesystem::path& cache,
                                                   std::uint64_t key) {
    return cache.empty() ? std::nullopt : assets::load_plant_versions(cache, key);
}

} // namespace

std::uint64_t Resource::next_release() noexcept {
    static std::uint64_t clock = 0; // main thread only, like every handle
    return ++clock;
}

ResidentMaterial::ResidentMaterial(materials::MaterialTable& table,
                                   const assets::MaterialAsset& material)
    : asset(material), texture_indices(empty_slots()),
      instance(table, params_for(material, texture_indices)) {}

// What a decode job shares with the main thread: the job writes it, the main thread
// reads it once the task has finished. An empty failure detail means the job could not even say
// why.
struct ResidencyManager::Decode {
    std::variant<ResolveResult, assets::DecodedImage, assets::ImportedModel, assets::MaterialAsset>
        result;
    // Of a mesh: its simplified versions were looked for and are in the result.
    bool versions = false;
    // Set by the main thread when nobody waits for the versions any more.
    std::atomic<bool> cancelled = false;

    template <typename T> void store(assets::LoadResult<T> loaded) {
        if (loaded) {
            result = std::move(*loaded);
        } else {
            result = std::move(loaded.error());
        }
    }
};

struct ResidencyManager::Pending {
    std::variant<std::shared_ptr<TextureResource>, std::shared_ptr<MeshResource>,
                 std::shared_ptr<MaterialResource>>
        resource;
    Priority priority = Priority::Scene;
    std::string source; // for messages
    Work work;
    std::shared_ptr<Decode> decode; // once started
    core::jobs::Pool::Handle task;  // until joined
    std::uint64_t uploaded = 0;     // bytes of level 0 or of the mesh streams

    [[nodiscard]] Resource& base() const noexcept {
        return std::visit([](const auto& held) -> Resource& { return *held; }, resource);
    }
    [[nodiscard]] bool decoded() const noexcept {
        return decode != nullptr && (task == nullptr || core::jobs::Pool::finished(task));
    }
};

// The simplified versions of a mesh that is already resident. Its file is read again: holding the
// data of every plant until its turn would cost far more memory than this costs time, once per
// machine.
struct ResidencyManager::VersionLoad {
    std::shared_ptr<MeshResource> resource;
    std::filesystem::path source;
    std::shared_ptr<Decode> decode; // once started
    core::jobs::Pool::Handle task;  // until joined
    assets::MeshAsset mesh;         // the new buffers, while they are filled
    std::uint64_t bytes = 0;
    std::uint64_t uploaded = 0;
};

ResidencyManager::ResidencyManager(rhi::Device& device, assets::AssetDatabase& database,
                                   core::jobs::Pool& pool)
    : device_(device), database_(database), pool_(pool) {}

ResidencyManager::~ResidencyManager() {
    for (const VersionLoad& load : version_loads_) {
        if (load.decode != nullptr) {
            load.decode->cancelled = true;
        }
    }
    // The jobs read project files: none may run on after the project's owner is gone.
    for (const Pending& pending : pending_) {
        if (pending.task != nullptr) {
            pool_.wait(pending.task);
        }
    }
    for (VersionLoad& load : version_loads_) {
        drop_versions(load);
    }
    const ResolveResult gone = import_failed("the asset's manager was destroyed");
    const auto end = [&](auto& map) {
        for (auto& [key, resource] : map) {
            release(*resource);
            resource->state = State::Failed;
            resource->failure = gone;
        }
    };
    end(materials_);
    end(textures_);
    end(meshes_);
}

void ResidencyManager::set_budget(const Budget& budget) noexcept {
    budget_ = budget;
    budget_.upload_bytes_per_frame = std::max(budget.upload_bytes_per_frame, kMinUploadBytes);
    over_budget_reported_ = false;
    stats_.peak_uploaded_bytes = 0;
}

Stats ResidencyManager::stats() const noexcept {
    Stats stats = stats_;
    stats.textures = texture_slots_;
    stats.meshes = static_cast<std::uint32_t>(meshes_.size());
    stats.materials = static_cast<std::uint32_t>(materials_.size());
    stats.loading = static_cast<std::uint32_t>(pending_.size());
    stats.simplifying = static_cast<std::uint32_t>(version_loads_.size());
    return stats;
}

void ResidencyManager::set_plant_cache(std::filesystem::path folder) {
    plant_cache_ = std::move(folder);
}

// ---- Requests ----

template <typename T>
bool ResidencyManager::enqueue(const std::shared_ptr<T>& resource, assets::AssetKind kind,
                               Priority priority) {
    assets::LoadResult<std::filesystem::path> source = database_.locate(resource->id, kind);
    if (!source) {
        resource->state = State::Failed;
        resource->failure = std::move(source.error());
        return false;
    }
    Pending& pending = pending_.emplace_back();
    pending.resource = resource;
    pending.priority = priority;
    pending.source = core::to_utf8(*source);
    pending.work = [kind, id = resource->id, path = std::move(*source)](Decode& decode) {
        switch (kind) {
        case assets::AssetKind::Mesh:
            decode.store(assets::read_mesh(path));
            break;
        case assets::AssetKind::Texture:
            decode.store(assets::read_texture(path));
            break;
        case assets::AssetKind::Environment:
            decode.store(read_environment_thumbnail(path));
            break;
        case assets::AssetKind::Material:
            decode.store(assets::read_material(id, path));
            break;
        }
    };
    return true;
}

TextureHandle ResidencyManager::request(const TextureKey& key, assets::AssetKind kind,
                                        Priority priority) {
    if (const auto it = textures_.find(key); it != textures_.end()) {
        if (priority == Priority::Scene) {
            raise(*it->second);
        }
        return TextureHandle(it->second);
    }
    auto resource = std::make_shared<TextureResource>();
    resource->id = key.id;
    resource->role = key.role;
    resource->generate_mips = kind == assets::AssetKind::Texture;
    if (enqueue(resource, kind, priority)) {
        textures_.emplace(key, resource);
    }
    return TextureHandle(std::move(resource));
}

TextureHandle ResidencyManager::request_texture(core::AssetId id, assets::TextureRole role,
                                                Priority priority) {
    return request({.id = id, .role = role}, assets::AssetKind::Texture, priority);
}

TextureHandle ResidencyManager::request_environment_thumbnail(core::AssetId id, Priority priority) {
    // Keyed like a colour texture: an id is never both an environment and a texture.
    return request({.id = id, .role = assets::TextureRole::Color}, assets::AssetKind::Environment,
                   priority);
}

MeshHandle ResidencyManager::request_mesh(core::AssetId id, Priority priority) {
    if (const auto it = meshes_.find(id); it != meshes_.end()) {
        if (priority == Priority::Scene) {
            raise(*it->second);
        }
        return MeshHandle(it->second);
    }
    auto resource = std::make_shared<MeshResource>();
    resource->id = id;
    if (enqueue(resource, assets::AssetKind::Mesh, priority)) {
        meshes_.emplace(id, resource);
    }
    return MeshHandle(std::move(resource));
}

MaterialHandle ResidencyManager::request_material(core::AssetId id, Priority priority) {
    if (const auto it = materials_.find(id); it != materials_.end()) {
        MaterialResource& known = *it->second;
        if (priority == Priority::Scene) {
            raise(known);
            known.priority = priority;
            for (const TextureHandle& texture : known.textures) {
                if (texture) {
                    raise(*texture.resource_);
                }
            }
        }
        return MaterialHandle(it->second);
    }
    auto resource = std::make_shared<MaterialResource>();
    resource->id = id;
    resource->priority = priority;
    if (enqueue(resource, assets::AssetKind::Material, priority)) {
        materials_.emplace(id, resource);
    }
    return MaterialHandle(std::move(resource));
}

TextureHandle ResidencyManager::find_texture(core::AssetId id, assets::TextureRole role) const {
    const auto it = textures_.find({.id = id, .role = role});
    if (it == textures_.end() || it->second->state != State::Resident) {
        return {};
    }
    return TextureHandle(it->second);
}

MeshHandle ResidencyManager::find_mesh(core::AssetId id) const {
    const auto it = meshes_.find(id);
    if (it == meshes_.end() || it->second->state != State::Resident) {
        return {};
    }
    return MeshHandle(it->second);
}

MaterialHandle ResidencyManager::find_material(core::AssetId id) const {
    const auto it = materials_.find(id);
    if (it == materials_.end() || it->second->state != State::Resident) {
        return {};
    }
    return MaterialHandle(it->second);
}

void ResidencyManager::raise(const Resource& resource) noexcept {
    if (resource.state == State::Resident) {
        return;
    }
    for (Pending& pending : pending_) {
        if (&pending.base() == &resource) {
            pending.priority = Priority::Scene;
            return;
        }
    }
}

void ResidencyManager::start(Pending& pending) {
    auto decode = std::make_shared<Decode>();
    const auto* mesh = std::get_if<std::shared_ptr<MeshResource>>(&pending.resource);
    const bool plant = mesh != nullptr && (*mesh)->simplified == Simplified::Wanted;
    pending.task = pool_.submit(
        [decode, work = pending.work, cache = plant ? plant_cache_ : std::filesystem::path{}] {
            try {
                work(*decode);
                auto* model = std::get_if<assets::ImportedModel>(&decode->result);
                if (cache.empty() || model == nullptr) {
                    return;
                }
                if (const auto kept =
                        kept_versions(cache, assets::plant_versions_key(model->mesh))) {
                    assets::add_plant_versions(model->mesh, *kept);
                    decode->versions = true;
                }
            } catch (...) {
                decode->result = ResolveResult{.status = ResolveStatus::ImportFailed, .detail = {}};
            }
        },
        core::jobs::Affinity::background);
    pending.decode = std::move(decode);
    pending.base().state = State::Loading;
}

// ---- The frame ----

void ResidencyManager::update() {
    ++frame_;
    std::erase_if(retiring_slots_, [&](std::uint64_t retired) {
        return frame_ > retired + device_.frames_in_flight() + 1;
    });

    // A material nobody references any more must not keep its textures loading.
    for (std::size_t i = incomplete_.size(); i-- > 0;) {
        const std::shared_ptr<MaterialResource> material = incomplete_[i];
        if (material->references == 0 && !material->material->dirty) {
            release(*material);
            forget(*material);
        }
    }
    for (auto it = pending_.begin(); it != pending_.end();) {
        // A running decode is left to end first: it may be asked for again until then.
        if (it->base().references == 0 && (it->decode == nullptr || it->decoded())) {
            abandon(*it);
            it = pending_.erase(it);
        } else {
            ++it;
        }
    }

    // A started upload first, then scene assets, then request order.
    std::uint64_t budget = budget_.upload_bytes_per_frame;
    for (;;) {
        const auto rank = [](const Pending& pending) {
            if (pending.uploaded != 0) {
                return 0;
            }
            return pending.priority == Priority::Scene ? 1 : 2;
        };
        auto next = pending_.end();
        for (auto it = pending_.begin(); it != pending_.end(); ++it) {
            if (it->decoded() && (next == pending_.end() || rank(*it) < rank(*next))) {
                next = it;
            }
        }
        if (next == pending_.end() || advance(*next, budget, true) != Progress::Done) {
            break;
        }
        pending_.erase(next);
    }
    update_versions(budget);
    stats_.uploaded_bytes = budget_.upload_bytes_per_frame - budget;
    stats_.peak_uploaded_bytes = std::max(stats_.peak_uploaded_bytes, stats_.uploaded_bytes);

    auto in_flight = static_cast<std::size_t>(std::ranges::count_if(
        pending_, [](const Pending& pending) { return pending.decode != nullptr; }));
    for (const Priority priority : {Priority::Scene, Priority::Preview}) {
        for (Pending& pending : pending_) {
            if (in_flight < kMaxLoadsInFlight && pending.decode == nullptr &&
                pending.priority == priority) {
                start(pending);
                ++in_flight;
            }
        }
    }
    // The versions last: a scene opens as fast without them.
    const bool opening = std::ranges::any_of(
        pending_, [](const Pending& pending) { return pending.priority == Priority::Scene; });
    in_flight += static_cast<std::size_t>(std::ranges::count_if(
        version_loads_, [](const VersionLoad& load) { return load.decode != nullptr; }));
    for (VersionLoad& load : version_loads_) {
        if (!opening && in_flight < kMaxLoadsInFlight && load.decode == nullptr) {
            start(load);
            ++in_flight;
        }
    }

    const std::vector<std::shared_ptr<MaterialResource>> waiting = incomplete_;
    for (const std::shared_ptr<MaterialResource>& material : waiting) {
        refresh(material);
    }
    if (!make_room(0, 0) && !over_budget_reported_) {
        over_budget_reported_ = true;
        AURORE_LOG_WARN("Assets",
                        "The assets in use exceed the budget: {} of {} MiB and {} of {} texture "
                        "slots",
                        stats_.resident_bytes >> 20U, budget_.memory_bytes >> 20U, texture_slots_,
                        budget_.texture_slots);
    }
}

ResidencyManager::Progress ResidencyManager::advance(Pending& pending, std::uint64_t& budget,
                                                     bool may_wait) {
    if (pending.task != nullptr) {
        pool_.wait(pending.task); // it has finished: this only ends the pool's ownership
        pending.task.reset();
    }
    return std::visit(
        [&](const auto& resource) {
            using T = std::remove_cvref_t<decltype(*resource)>;
            if (const auto* failure = std::get_if<ResolveResult>(&pending.decode->result)) {
                return fail(*resource, failure->detail.empty()
                                           ? import_failed("reading " + pending.source + " failed")
                                           : *failure);
            }
            if constexpr (std::is_same_v<T, TextureResource>) {
                return advance_texture(pending, *resource, budget, may_wait);
            } else if constexpr (std::is_same_v<T, MeshResource>) {
                const Progress progress = advance_mesh(pending, *resource, budget);
                if (resource->state == State::Resident &&
                    resource->simplified == Simplified::Wanted) {
                    if (pending.decode->versions) {
                        resource->simplified = Simplified::Ready;
                    } else {
                        queue_versions(resource);
                    }
                }
                return progress;
            } else {
                return create_material(pending, resource);
            }
        },
        pending.resource);
}

ResidencyManager::Progress
ResidencyManager::begin_texture(Pending& pending, TextureResource& texture, bool may_wait) {
    const auto& image = std::get<assets::DecodedImage>(pending.decode->result);
    const rhi::TextureDesc desc{.width = image.width,
                                .height = image.height,
                                .format = format_of(texture.role),
                                .generate_mips = texture.generate_mips};
    const std::uint64_t bytes = texture_bytes(desc);
    const bool preview = pending.priority == Priority::Preview;
    const std::uint32_t reserve = preview ? kPreviewTextureReserve : 0;
    const bool fits = make_room(bytes, 1 + reserve);
    // The device's table is the hard limit. A destroyed texture's slot comes back late.
    while (device_.free_texture_slots() + retiring_slots_.size() <= reserve &&
           evict_one(Need::TextureSlot)) {
    }
    const std::uint32_t free_slots = device_.free_texture_slots();
    if (free_slots <= reserve && !retiring_slots_.empty() && may_wait) {
        return Progress::NoSlotYet;
    }
    if (preview && (!fits || free_slots <= reserve)) {
        texture.refused_room = true;
        return fail(texture, import_failed("the asset budget or the texture capacity leaves no "
                                           "room for a preview of " +
                                           pending.source));
    }
    std::string problem;
    try {
        texture.texture = device_.begin_texture(desc);
    } catch (const std::exception& e) {
        problem = e.what();
    }
    if (!texture.texture.valid()) {
        return fail(texture,
                    import_failed("the device could not create the " + std::to_string(image.width) +
                                  "x" + std::to_string(image.height) + " texture of " +
                                  pending.source + " (the texture capacity may be exhausted)" +
                                  (problem.empty() ? std::string() : ": " + problem)));
    }
    texture.bytes = bytes;
    stats_.resident_bytes += bytes;
    ++texture_slots_;
    return Progress::Done;
}

ResidencyManager::Progress ResidencyManager::advance_texture(Pending& pending,
                                                             TextureResource& texture,
                                                             std::uint64_t& budget, bool may_wait) {
    const auto& image = std::get<assets::DecodedImage>(pending.decode->result);
    const std::uint64_t row_bytes = std::uint64_t{image.width} * 4;
    if (budget < row_bytes) {
        return Progress::OutOfBudget;
    }
    if (!texture.texture.valid()) {
        const Progress begun = begin_texture(pending, texture, may_wait);
        if (!texture.texture.valid()) {
            return begun;
        }
    }

    const std::uint64_t left = image.rgba8.size() - pending.uploaded;
    const std::uint64_t size = std::min(left, budget / row_bytes * row_bytes);
    std::string problem;
    try {
        device_.upload_texture_rows(texture.texture,
                                    static_cast<std::uint32_t>(pending.uploaded / row_bytes),
                                    std::span(image.rgba8)
                                        .subspan(static_cast<std::size_t>(pending.uploaded),
                                                 static_cast<std::size_t>(size)));
    } catch (const std::exception& e) {
        problem = std::string(" failed: ") + e.what();
    }
    if (!problem.empty()) {
        return fail(texture, import_failed("uploading " + pending.source + problem));
    }
    budget -= size;
    pending.uploaded += size;
    if (size < left) {
        return Progress::OutOfBudget;
    }
    texture.state = State::Resident;
    return Progress::Done;
}

namespace {

// What stays on the CPU once the buffers of `model` are filled.
void take_model(MeshResource& mesh, assets::ImportedModel& model) {
    mesh.nodes = std::move(model.nodes);
    mesh.has_nodes = true;
    mesh.skeleton = std::move(model.skeleton);
    mesh.clips = std::move(model.clips);
}

} // namespace

ResidencyManager::Progress ResidencyManager::advance_mesh(Pending& pending, MeshResource& mesh,
                                                          std::uint64_t& budget) {
    auto& model = std::get<assets::ImportedModel>(pending.decode->result);
    const std::uint64_t bytes = assets::mesh_bytes(model.mesh);
    const std::uint64_t limit = budget / 4 * 4;
    if (limit == 0) {
        return Progress::OutOfBudget;
    }
    if (mesh.bytes == 0 && !make_room(bytes, 0) && pending.priority == Priority::Preview) {
        return fail(mesh, import_failed("the asset budget leaves no room for a preview of " +
                                        pending.source));
    }
    std::string problem;
    try {
        if (mesh.bytes == 0) {
            mesh.mesh = assets::create_mesh_buffers(device_, model.mesh);
            mesh.bytes = bytes;
            stats_.resident_bytes += bytes;
        }
        const std::uint64_t copied =
            assets::upload_mesh_bytes(device_, mesh.mesh, model.mesh, pending.uploaded, limit);
        pending.uploaded += copied;
        budget -= copied;
    } catch (const std::exception& e) {
        problem = std::string(" failed: ") + e.what();
    }
    if (!problem.empty()) {
        return fail(mesh, import_failed("importing " + pending.source + problem));
    }
    if (pending.uploaded < bytes) {
        return Progress::OutOfBudget;
    }
    take_model(mesh, model);
    mesh.state = State::Resident;
    return Progress::Done;
}

// ---- Simplified versions ----

void ResidencyManager::request_versions(const MeshHandle& mesh) {
    MeshResource& resource = *mesh.resource_;
    if (resource.simplified != Simplified::Unwanted) {
        return;
    }
    resource.simplified = Simplified::Wanted;
    if (resource.state == State::Resident) {
        queue_versions(mesh.resource_);
    }
}

void ResidencyManager::queue_versions(const std::shared_ptr<MeshResource>& mesh) {
    assets::LoadResult<std::filesystem::path> source =
        database_.locate(mesh->id, assets::AssetKind::Mesh);
    if (!mesh->owned || !source) {
        mesh->simplified = Simplified::Ready; // made without a file
        return;
    }
    VersionLoad& load = version_loads_.emplace_back();
    load.resource = mesh;
    load.source = std::move(*source);
}

void ResidencyManager::start(VersionLoad& load) {
    auto decode = std::make_shared<Decode>();
    load.task = pool_.submit(
        [decode, source = load.source, cache = plant_cache_] {
            try {
                assets::LoadResult<assets::ImportedModel> model = assets::read_mesh(source);
                if (model && !decode->cancelled) {
                    const std::uint64_t key = assets::plant_versions_key(model->mesh);
                    std::optional<assets::PlantVersions> made = kept_versions(cache, key);
                    if (!made) {
                        made = assets::make_plant_versions(model->mesh, &decode->cancelled);
                        if (decode->cancelled) {
                            return;
                        }
                        if (!cache.empty()) {
                            if (const auto kept = assets::store_plant_versions(cache, key, *made);
                                !kept) {
                                AURORE_LOG_WARN("Assets",
                                                "The simplified versions of {} are not kept: {}",
                                                core::to_utf8(source), kept.error().message);
                            }
                        }
                    }
                    assets::add_plant_versions(model->mesh, *made);
                }
                decode->store(std::move(model));
            } catch (...) {
                decode->result = ResolveResult{.status = ResolveStatus::ImportFailed, .detail = {}};
            }
        },
        core::jobs::Affinity::background);
    load.decode = std::move(decode);
}

void ResidencyManager::update_versions(std::uint64_t& budget) {
    for (auto it = version_loads_.begin(); it != version_loads_.end();) {
        if (it->resource->references == 0 && it->decode != nullptr) {
            it->decode->cancelled = true;
        }
        const bool ended = it->task == nullptr || core::jobs::Pool::finished(it->task);
        const bool cancelled =
            it->decode != nullptr ? it->decode->cancelled.load() : it->resource->references == 0;
        if (ended && cancelled) {
            drop_versions(*it);
        } else if (!ended || it->decode == nullptr ||
                   advance_versions(*it, budget) != Progress::Done) {
            ++it;
            continue;
        }
        it = version_loads_.erase(it);
    }
}

void ResidencyManager::drop_versions(VersionLoad& load) noexcept {
    if (load.task != nullptr) {
        pool_.wait(load.task);
        load.task.reset();
    }
    assets::destroy_mesh_buffers(device_, load.mesh);
    stats_.resident_bytes -= std::exchange(load.bytes, 0);
    load.resource->simplified = Simplified::Unwanted; // asked for again, they start over
}

ResidencyManager::Progress ResidencyManager::advance_versions(VersionLoad& load,
                                                              std::uint64_t& budget) {
    if (load.task != nullptr) {
        pool_.wait(load.task);
        load.task.reset();
    }
    MeshResource& resource = *load.resource;
    const auto give_up = [&](std::string_view cause) {
        AURORE_LOG_WARN("Assets", "The plant {} keeps its full detail: {}",
                        core::to_utf8(load.source), cause);
        drop_versions(load);
        resource.simplified = Simplified::Ready;
        return Progress::Done;
    };
    if (const auto* failure = std::get_if<ResolveResult>(&load.decode->result)) {
        return give_up(failure->detail.empty() ? "reading it failed" : failure->detail);
    }
    const assets::MeshData& mesh = std::get<assets::ImportedModel>(load.decode->result).mesh;
    const auto same_part = [](const assets::SubMesh& a, const assets::SubMesh& b) {
        return a.first_index == b.first_index && a.index_count == b.index_count;
    };
    if (!std::ranges::equal(mesh.sub_meshes, resource.mesh.sub_meshes, same_part)) {
        return give_up("its file changed since it was loaded");
    }
    if (mesh.versions.empty()) {
        resource.simplified = Simplified::Ready;
        return Progress::Done;
    }
    const std::uint64_t bytes = assets::mesh_bytes(mesh);
    const std::uint64_t limit = budget / 4 * 4;
    if (limit == 0) {
        return Progress::OutOfBudget;
    }
    std::string problem;
    try {
        if (load.bytes == 0) {
            static_cast<void>(make_room(bytes, 0));
            load.mesh = assets::create_mesh_buffers(device_, mesh);
            load.bytes = bytes;
            stats_.resident_bytes += bytes;
        }
        const std::uint64_t copied =
            assets::upload_mesh_bytes(device_, load.mesh, mesh, load.uploaded, limit);
        load.uploaded += copied;
        budget -= copied;
    } catch (const std::exception& e) {
        problem = std::string("the upload failed: ") + e.what();
    }
    if (!problem.empty()) {
        return give_up(problem);
    }
    if (load.uploaded < bytes) {
        return Progress::OutOfBudget;
    }
    release(resource);
    resource.mesh = std::exchange(load.mesh, {});
    resource.bytes = std::exchange(load.bytes, 0);
    resource.simplified = Simplified::Ready;
    AURORE_LOG_INFO("Assets", "{}: {} simplified versions ready", core::to_utf8(load.source),
                    resource.mesh.versions.size());
    return Progress::Done;
}

ResidencyManager::Progress
ResidencyManager::create_material(const Pending& pending,
                                  const std::shared_ptr<MaterialResource>& material) {
    const auto& asset = std::get<assets::MaterialAsset>(pending.decode->result);
    const std::uint32_t reserve =
        pending.priority == Priority::Preview ? kPreviewMaterialReserve : 0;
    while (material_table_.free_count() <= reserve && evict_one(Need::MaterialSlot)) {
    }
    if (material_table_.free_count() <= reserve) {
        return fail(*material,
                    import_failed("no material slot is available for " + material->id.to_string() +
                                  " (the " + std::to_string(materials::MaterialTable::kCapacity) +
                                  "-material capacity is exhausted)"));
    }
    material->material.emplace(material_table_, asset);
    for (std::size_t i = 0; i < kTextureSlotCount; ++i) {
        if (!asset.textures[i].is_null()) {
            material->textures[i] = request_texture(
                asset.textures[i], assets::role_of(static_cast<TextureSlot>(i)), pending.priority);
        }
    }
    material->state = State::Resident;
    incomplete_.push_back(material);
    refresh(material);
    return Progress::Done;
}

void ResidencyManager::refresh(const std::shared_ptr<MaterialResource>& material) {
    if (material->state != State::Resident || !material->material) {
        return;
    }
    ResidentMaterial& resident = *material->material;
    bool complete = true;
    for (std::size_t i = 0; i < kTextureSlotCount; ++i) {
        TextureHandle& texture = material->textures[i];
        if (texture && texture.state() == State::Failed && texture.resource_->refused_room) {
            if (material->priority == Priority::Preview) {
                // Not kept without its textures: a scene may ask for it next.
                static_cast<void>(fail(*material, ResolveResult(texture.failure())));
                return;
            }
            texture = request_texture(resident.asset.textures[i],
                                      assets::role_of(static_cast<TextureSlot>(i)));
        }
        resident.texture_indices[i] = rhi::kInvalidBindlessIndex;
        if (const TextureResource* loaded = texture.get()) {
            resident.texture_indices[i] = loaded->texture.bindless_index;
        } else if (texture && texture.state() == State::Failed) {
            const core::AssetId id = resident.asset.textures[i];
            report_unusable_texture(material->id, static_cast<TextureSlot>(i), id,
                                    texture.failure().detail);
            resident.unresolved_textures.push_back(id);
            texture = {};
        } else if (texture) {
            complete = false;
        }
    }
    resident.instance.set_params(params_for(resident.asset, resident.texture_indices));
    material->complete = complete;
    if (complete) {
        std::erase(incomplete_, material);
    }
}

void ResidencyManager::report_unusable_texture(core::AssetId material, TextureSlot slot,
                                               core::AssetId texture, std::string_view detail) {
    if (reported_textures_.insert(texture).second) {
        AURORE_LOG_WARN(
            "Assets", "Material {}: the {} texture {} cannot be used and the slot stays empty: {}",
            material.to_string(), assets::slot_key(slot), texture.to_string(), detail);
    }
}

// ---- Blocking completion ----

void ResidencyManager::settle(const Resource& resource, std::uint64_t budget) {
    const auto it = std::ranges::find_if(
        pending_, [&](const Pending& pending) { return &pending.base() == &resource; });
    if (it == pending_.end()) {
        return;
    }
    it->priority = Priority::Scene;
    if (it->decode == nullptr) {
        start(*it);
    }
    if (it->task != nullptr) {
        pool_.wait(it->task);
        it->task.reset();
    }
    if (advance(*it, budget, false) == Progress::Done) {
        pending_.erase(it);
    }
}

void ResidencyManager::finish(const TextureHandle& texture) {
    settle(*texture.resource_, kNoLimit);
}

void ResidencyManager::finish(const MeshHandle& mesh) {
    settle(*mesh.resource_, kNoLimit);
}

void ResidencyManager::finish_versions(const MeshHandle& mesh) {
    finish(mesh);
    const auto load = std::ranges::find(version_loads_, mesh.resource_, &VersionLoad::resource);
    if (load == version_loads_.end()) {
        return;
    }
    if (load->decode == nullptr || load->decode->cancelled) {
        if (load->task != nullptr) {
            pool_.wait(load->task);
        }
        start(*load);
    }
    std::uint64_t budget = kNoLimit;
    static_cast<void>(advance_versions(*load, budget));
    version_loads_.erase(load);
}

void ResidencyManager::finish(const MaterialHandle& material) {
    const std::shared_ptr<MaterialResource> resource = material.resource_;
    resource->priority = Priority::Scene;
    settle(*resource, kNoLimit);
    while (resource->state == State::Resident && !resource->complete) {
        for (const TextureHandle& texture : resource->textures) {
            if (texture) {
                finish(texture);
            }
        }
        refresh(resource);
    }
}

void ResidencyManager::wait_decoded(const MeshHandle& mesh) {
    settle(*mesh.resource_, 0);
}

void ResidencyManager::wait_decoded(const MaterialHandle& material) {
    settle(*material.resource_, 0); // a material needs no upload: it is created
}

// ---- Content without a load ----

MeshHandle ResidencyManager::adopt_mesh(core::AssetId id, assets::MeshAsset mesh) {
    if (meshes_.contains(id)) {
        throw std::invalid_argument("adopt_mesh: id is already registered: " + id.to_string());
    }
    auto resource = std::make_shared<MeshResource>();
    resource->id = id;
    resource->state = State::Resident;
    resource->mesh = std::move(mesh);
    resource->owned = false;
    meshes_.emplace(id, resource);
    return MeshHandle(std::move(resource));
}

MeshHandle ResidencyManager::insert_mesh(core::AssetId id, assets::ImportedModel model) {
    if (const auto it = meshes_.find(id); it != meshes_.end()) {
        const std::shared_ptr<MeshResource> resource = it->second;
        const bool referenced = resource->references != 0;
        MeshHandle known(resource);
        finish(known);
        if (known.get() != nullptr) {
            if (referenced || !resource->owned) {
                return known;
            }
            static_cast<void>(fail(*resource, import_failed("the model was imported again")));
        }
    }
    const std::uint64_t bytes = assets::mesh_bytes(model.mesh);
    static_cast<void>(make_room(bytes, 0));
    auto resource = std::make_shared<MeshResource>();
    resource->id = id;
    resource->mesh = assets::create_mesh_buffers(device_, model.mesh);
    assets::MeshBufferGuard guard(device_, resource->mesh);
    static_cast<void>(assets::upload_mesh_bytes(device_, resource->mesh, model.mesh, 0, bytes));
    meshes_.emplace(id, resource);
    guard.release();
    resource->bytes = bytes;
    stats_.resident_bytes += bytes;
    take_model(*resource, model);
    resource->state = State::Resident;
    return MeshHandle(std::move(resource));
}

// ---- Eviction ----

template <typename T>
ResidencyManager::Progress ResidencyManager::fail(T& resource, ResolveResult failure) {
    release(resource);
    resource.state = State::Failed;
    resource.failure = std::move(failure);
    forget(resource);
    return Progress::Done;
}

void ResidencyManager::abandon(Pending& pending) {
    if (pending.task != nullptr) {
        pool_.wait(pending.task);
    }
    std::visit(
        [&](const auto& resource) {
            static_cast<void>(fail(*resource, import_failed("the load was cancelled")));
        },
        pending.resource);
}

void ResidencyManager::forget(const TextureResource& texture) noexcept {
    const auto it = textures_.find({.id = texture.id, .role = texture.role});
    if (it != textures_.end() && it->second.get() == &texture) {
        textures_.erase(it);
    }
}

void ResidencyManager::forget(const MeshResource& mesh) noexcept {
    const auto it = meshes_.find(mesh.id);
    if (it != meshes_.end() && it->second.get() == &mesh) {
        meshes_.erase(it);
    }
}

void ResidencyManager::forget(const MaterialResource& material) noexcept {
    // The map and `incomplete_` hold the last owners: look the map up before either lets go.
    const auto it = materials_.find(material.id);
    const bool known = it != materials_.end() && it->second.get() == &material;
    std::erase_if(incomplete_, [&](const auto& held) { return held.get() == &material; });
    if (known) {
        materials_.erase(it);
    }
}

void ResidencyManager::release(TextureResource& texture) noexcept {
    if (texture.texture.valid()) {
        device_.destroy_texture(texture.texture);
        texture.texture = {};
        --texture_slots_;
        retiring_slots_.push_back(frame_);
    }
    stats_.resident_bytes -= std::exchange(texture.bytes, 0);
}

void ResidencyManager::release(MeshResource& mesh) noexcept {
    if (mesh.owned) {
        assets::destroy_mesh_buffers(device_, mesh.mesh);
    }
    mesh.mesh = {};
    stats_.resident_bytes -= std::exchange(mesh.bytes, 0);
}

void ResidencyManager::release(MaterialResource& material) noexcept {
    material.material.reset();
    for (TextureHandle& texture : material.textures) {
        // Its textures were last used when it was, not now.
        const std::shared_ptr<TextureResource> held = texture.resource_;
        texture = {};
        if (held != nullptr && held->references == 0) {
            held->released_at = material.released_at;
        }
    }
}

bool ResidencyManager::evict_one(Need need) {
    std::shared_ptr<Resource> oldest;
    std::variant<std::monostate, TextureResource*, MeshResource*, MaterialResource*> victim;
    const auto consider = [&](const auto& resource) {
        if (resource->state == State::Resident && resource->references == 0 &&
            (oldest == nullptr || resource->released_at < oldest->released_at)) {
            oldest = resource;
            victim = resource.get();
        }
    };
    if (need != Need::MaterialSlot) {
        for (const auto& [key, texture] : textures_) {
            consider(texture);
        }
    }
    if (need == Need::Memory) {
        for (const auto& [id, mesh] : meshes_) {
            if (mesh->owned) {
                consider(mesh);
            }
        }
    }
    for (const auto& [id, material] : materials_) {
        // A material without textures gives back only its table slot.
        const bool useful =
            need == Need::MaterialSlot ||
            std::ranges::any_of(material->textures, [](const TextureHandle& texture) {
                return static_cast<bool>(texture);
            });
        if (useful && material->material && !material->material->dirty) {
            consider(material);
        }
    }
    if (oldest == nullptr) {
        return false;
    }
    std::visit(
        [&](auto resource) {
            if constexpr (!std::is_same_v<decltype(resource), std::monostate>) {
                release(*resource);
                forget(*resource);
            }
        },
        victim);
    ++stats_.evictions;
    return true;
}

bool ResidencyManager::make_room(std::uint64_t bytes, std::uint32_t slots) {
    const auto memory_fits = [&] { return stats_.resident_bytes + bytes <= budget_.memory_bytes; };
    const auto slots_fit = [&] { return texture_slots_ + slots <= budget_.texture_slots; };
    while (!memory_fits() && evict_one(Need::Memory)) {
    }
    while (!slots_fit() && evict_one(Need::TextureSlot)) {
    }
    return memory_fits() && slots_fit();
}

void ResidencyManager::evict_unreferenced() {
    while (evict_one(Need::Memory) || evict_one(Need::MaterialSlot)) {
    }
}

// ---- Material edits ----

ResolveResult ResidencyManager::update_material(core::AssetId id,
                                                const assets::MaterialAsset& edited) {
    const MaterialHandle handle = find_material(id);
    if (!handle) {
        return {.status = ResolveStatus::NotInCatalog,
                .detail = "material " + id.to_string() + " is not resident"};
    }
    std::string problem;
    try {
        assets::validate_material(edited);
    } catch (const std::exception& e) {
        problem = e.what();
    }
    if (!problem.empty()) {
        return import_failed("material " + id.to_string() + " was not changed: " + problem);
    }
    MaterialResource& material = *handle.resource_;
    ResidentMaterial& resident = *material.material;
    if (edited == resident.asset) {
        return {.status = ResolveStatus::AlreadyLoaded, .detail = {}};
    }

    // Load every changed texture before touching the material, so a refusal changes nothing.
    std::array<TextureHandle, kTextureSlotCount> textures = material.textures;
    for (std::size_t i = 0; i < kTextureSlotCount; ++i) {
        const core::AssetId texture = edited.textures[i];
        if (texture == resident.asset.textures[i]) {
            continue;
        }
        textures[i] = {};
        if (texture.is_null()) {
            continue;
        }
        TextureHandle loaded =
            request_texture(texture, assets::role_of(static_cast<TextureSlot>(i)));
        finish(loaded);
        if (loaded.state() != State::Failed) {
            textures[i] = std::move(loaded);
            continue;
        }
        // The file's own unresolvable reference (restored by an undo) leaves the slot empty.
        if (std::ranges::find(resident.unresolved_textures, texture) ==
            resident.unresolved_textures.end()) {
            ResolveResult refused = loaded.failure();
            refused.detail = "material " + id.to_string() + " was not changed: " + refused.detail;
            return refused;
        }
    }

    material.textures = std::move(textures);
    material.priority = Priority::Scene;
    if (!resident.dirty) {
        resident.saved = resident.asset;
    }
    resident.asset = edited;
    resident.dirty = edited != resident.saved;
    refresh(handle.resource_);
    if (std::ranges::find(updated_materials_, id) == updated_materials_.end()) {
        updated_materials_.push_back(id);
    }
    return {.status = ResolveStatus::Loaded, .detail = {}};
}

void ResidencyManager::mark_saved(core::AssetId id) noexcept {
    if (const auto it = materials_.find(id); it != materials_.end() && it->second->material) {
        it->second->material->dirty = false;
    }
}

std::vector<core::AssetId> ResidencyManager::dirty_materials() const {
    std::vector<core::AssetId> dirty;
    for (const auto& [id, material] : materials_) {
        if (material->material && material->material->dirty) {
            dirty.push_back(id);
        }
    }
    return dirty;
}

std::vector<core::AssetId> ResidencyManager::take_updated_materials() {
    return std::exchange(updated_materials_, {});
}

} // namespace aurore::residency
