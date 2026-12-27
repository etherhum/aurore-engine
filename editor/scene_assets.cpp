#include "scene_assets.hpp"

#include <aurore/assets/asset_metadata.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <algorithm>
#include <expected>
#include <stdexcept>
#include <string>
#include <utility>

namespace aurore::editor {
using namespace aurore::assets;
using residency::ResidentMaterial;

using residency::State;

template <typename Map, typename Request, typename Settle>
ResolveResult SceneAssets::hold(Map& map, const typename Map::key_type& key, Request&& request,
                                Settle&& settle) {
    if (const auto it = map.find(key); it != map.end()) {
        it->second.scene = scene_;
        if (it->second.handle.state() == State::Resident) {
            settle(it->second.handle); // a material's textures
            return {.status = ResolveStatus::AlreadyLoaded, .detail = {}};
        }
    }
    auto handle = request();
    settle(handle);
    if (handle.state() == State::Failed) {
        map.erase(key);
        return handle.failure();
    }
    auto& held = map[key];
    held.handle = std::move(handle);
    held.scene = scene_;
    return {.status = ResolveStatus::Loaded, .detail = {}};
}

void SceneAssets::end_scene() {
    std::erase_if(textures_, [&](const auto& item) { return item.second.scene != scene_; });
    std::erase_if(meshes_, [&](const auto& item) {
        return item.second.scene != scene_ && !item.second.builtin;
    });
    std::erase_if(materials_, [&](const auto& item) {
        return item.second.scene != scene_ && !material_dirty(item.first);
    });
}

RescanResult SceneAssets::rescan_project() {
    RescanResult result = database.rescan_project();
    if (result.ok) {
        std::erase_if(textures_,
                      [](const auto& item) { return item.second.handle.state() == State::Failed; });
        residency.evict_unreferenced();
    }
    return result;
}

core::AssetId SceneAssets::load_mesh(const std::filesystem::path& gltf_path) {
    const std::expected<AssetMetadata, core::Error> metadata =
        load_or_create_sidecar(gltf_path, "gltf_mesh_importer", 1, AssetKind::Mesh);
    if (!metadata) {
        throw std::runtime_error(metadata.error().message);
    }
    if (metadata->kind != AssetKind::Mesh) {
        throw std::runtime_error("load_mesh: " + core::to_utf8(gltf_path) + ": " +
                                 std::string(to_string(metadata->kind)) + " asset, not a mesh");
    }
    // A second call for the same path reads the same id and skips the import and the upload.
    if (find(metadata->id) == nullptr) {
        meshes_[metadata->id] = {
            .handle = residency.insert_mesh(metadata->id, import_gltf_mesh(gltf_path)),
            .scene = scene_};
    }
    return metadata->id;
}

core::AssetId SceneAssets::register_procedural_mesh(MeshAsset asset) {
    const core::AssetId id = core::AssetId::generate();
    register_builtin_mesh(id, std::move(asset));
    return id;
}

void SceneAssets::register_builtin_mesh(core::AssetId id, MeshAsset asset) {
    if (id.is_null()) {
        throw std::invalid_argument("register_builtin_mesh: the null AssetId is not a valid id");
    }
    residency::MeshHandle handle = residency.adopt_mesh(id, std::move(asset));
    meshes_[id] = {.handle = std::move(handle), .scene = scene_, .builtin = true};
}

ResolveResult SceneAssets::resolve(core::AssetId id) {
    return hold(
        meshes_, id, [&] { return residency.request_mesh(id); },
        [&](const residency::MeshHandle& mesh) { residency.finish(mesh); });
}

ResolveResult SceneAssets::stream(core::AssetId id) {
    if (blocking_) {
        return resolve(id);
    }
    return hold(
        meshes_, id, [&] { return residency.request_mesh(id); },
        [&](const residency::MeshHandle& mesh) { residency.wait_decoded(mesh); });
}

ResolveResult SceneAssets::stream_plant(core::AssetId id) {
    return hold(
        meshes_, id, [&] { return residency.request_mesh(id); },
        [&](const residency::MeshHandle& mesh) {
            residency.request_versions(mesh);
            if (blocking_) {
                residency.finish_versions(mesh);
            } else {
                residency.wait_decoded(mesh);
            }
        });
}

void SceneAssets::simplify(core::AssetId id) {
    if (const auto it = meshes_.find(id); it != meshes_.end()) {
        residency.request_versions(it->second.handle);
        if (blocking_) {
            residency.finish_versions(it->second.handle);
        }
    }
}

ProjectImport SceneAssets::import_project_mesh(const std::filesystem::path& source) {
    PendingImport pending = database.begin_project_mesh_import(source);
    ProjectImport result{.id = pending.id(), .warnings = {}};
    if (find(result.id) == nullptr) {
        ImportedModel model = import_gltf_mesh(pending.source());
        result.warnings = std::move(model.warnings);
        meshes_[result.id] = {.handle = residency.insert_mesh(result.id, std::move(model)),
                              .scene = scene_};
    }
    pending.commit();
    return result;
}

const MeshAsset* SceneAssets::find(core::AssetId id) const noexcept {
    const auto it = meshes_.find(id);
    const residency::MeshResource* mesh = it != meshes_.end() ? it->second.handle.get() : nullptr;
    return mesh != nullptr ? &mesh->mesh : nullptr;
}

const std::vector<ModelNode>* SceneAssets::find_nodes(core::AssetId id) const noexcept {
    const auto it = meshes_.find(id);
    const residency::MeshResource* mesh = it != meshes_.end() ? it->second.handle.get() : nullptr;
    return mesh != nullptr && mesh->has_nodes ? &mesh->nodes : nullptr;
}

SceneAssets::Animation SceneAssets::find_animation(core::AssetId id) const noexcept {
    const auto it = meshes_.find(id);
    const residency::MeshResource* mesh = it != meshes_.end() ? it->second.handle.get() : nullptr;
    if (mesh == nullptr || mesh->skeleton.joints.empty()) {
        return {};
    }
    return {.skeleton = &mesh->skeleton, .clips = &mesh->clips};
}

ResolveResult SceneAssets::resolve_environment(core::AssetId id) {
    if (environment_ && environment_->id == id) {
        return {.status = ResolveStatus::AlreadyLoaded, .detail = {}};
    }
    LoadResult<HdrImage> image = database.load_environment(id);
    if (!image) {
        return std::move(image.error());
    }
    environment_ = ResidentEnvironment{.id = id, .image = std::move(*image)};
    return {.status = ResolveStatus::Loaded, .detail = {}};
}

const ResidentEnvironment* SceneAssets::find_environment(core::AssetId id) const noexcept {
    return environment_ && environment_->id == id ? &*environment_ : nullptr;
}

ResolveResult SceneAssets::resolve_texture(core::AssetId id, TextureRole role) {
    return hold(
        textures_, {.id = id, .role = role}, [&] { return residency.request_texture(id, role); },
        [&](const residency::TextureHandle& texture) { residency.finish(texture); });
}

std::uint32_t SceneAssets::stream_texture(core::AssetId id, TextureRole role) {
    Held<residency::TextureResource>& held = textures_[{.id = id, .role = role}];
    held.scene = scene_;
    if (!held.handle) {
        held.handle = residency.request_texture(id, role);
        held.reported = false;
        if (blocking_) {
            residency.finish(held.handle);
        }
    }
    if (held.handle.state() == State::Failed && !std::exchange(held.reported, true)) {
        // The failed handle is kept, so the file is not read again every frame.
        AURORE_LOG_WARN("Assets", "Texture {} cannot be used: {}", id.to_string(),
                        held.handle.failure().detail);
    }
    const residency::TextureResource* texture = held.handle.get();
    return texture != nullptr ? texture->texture.bindless_index : rhi::kInvalidBindlessIndex;
}

const rhi::Texture* SceneAssets::find_texture(core::AssetId id, TextureRole role) const noexcept {
    // Also those only a material holds.
    const residency::TextureHandle handle = residency.find_texture(id, role);
    return handle ? &handle.get()->texture : nullptr;
}

ResolveResult SceneAssets::resolve_material(core::AssetId id) {
    return hold(
        materials_, id, [&] { return residency.request_material(id); },
        [&](const residency::MaterialHandle& material) { residency.finish(material); });
}

ResolveResult SceneAssets::stream_material(core::AssetId id) {
    if (blocking_) {
        return resolve_material(id);
    }
    return hold(
        materials_, id, [&] { return residency.request_material(id); },
        [&](const residency::MaterialHandle& material) { residency.wait_decoded(material); });
}

const ResidentMaterial* SceneAssets::find_material(core::AssetId id) const noexcept {
    const auto it = materials_.find(id);
    const residency::MaterialResource* material =
        it != materials_.end() ? it->second.handle.get() : nullptr;
    return material != nullptr ? &*material->material : nullptr;
}

bool SceneAssets::material_dirty(core::AssetId id) const noexcept {
    const ResidentMaterial* resident = find_material(id);
    return resident != nullptr && resident->dirty;
}

std::vector<core::AssetId> SceneAssets::dirty_materials() const {
    std::vector<core::AssetId> dirty = residency.dirty_materials();
    // The catalog's own ordering (lossless UTF-8 generic form), so it matches entries_of_kind.
    const auto path_of = [this](core::AssetId id) {
        const CatalogEntry* entry = database.catalog().find(id);
        return entry != nullptr ? entry->relative_path.lexically_normal().generic_u8string()
                                : std::u8string();
    };
    std::ranges::sort(
        dirty, [&path_of](core::AssetId a, core::AssetId b) { return path_of(a) < path_of(b); });
    return dirty;
}

SaveResult SceneAssets::save_material(core::AssetId id) {
    const ResidentMaterial* resident = find_material(id);
    if (resident == nullptr) {
        return {.saved = false, .detail = "material " + id.to_string() + " is not resident"};
    }
    if (!resident->dirty) {
        return {.saved = true, .detail = {}};
    }
    SaveResult result = database.save_material(id, resident->asset);
    if (result.saved) {
        residency.mark_saved(id);
    }
    return result;
}

} // namespace aurore::editor
