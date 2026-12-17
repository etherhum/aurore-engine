#include <aurore/core/logging.hpp>

#include <cstdint>
#include <string>
#include <utility>

#include "aurore/assets/asset_manager.hpp"

// Transient preview loads (0023:T002, ADR-0022 section 3). The decode and creation code is
// AssetManager's own (load_texture, load_model, load_material); this file only decides what
// is reused, what is budgeted and what is released.

namespace aurore::assets {

namespace {

// Whether `needed` more slots can be taken while at least `reserve` stay free.
bool leaves_reserve(std::uint32_t free_slots, std::uint32_t needed,
                    std::uint32_t reserve) noexcept {
    return free_slots >= needed + reserve;
}

} // namespace

void AssetManager::report_preview_failure(core::AssetId id, std::string_view detail) {
    if (reported_previews_.insert(id).second) {
        AURORE_LOG_WARN("Assets", "Cannot preview asset {}: {}", id.to_string(), detail);
    }
}

PreviewScope AssetManager::begin_preview() {
    return PreviewScope(*this);
}

PreviewScope::PreviewScope(PreviewScope&& other) noexcept
    : manager_(std::exchange(other.manager_, nullptr)), textures_(std::move(other.textures_)),
      materials_(std::move(other.materials_)), meshes_(std::move(other.meshes_)) {}

PreviewScope::~PreviewScope() {
    release();
}

void PreviewScope::release() noexcept {
    if (manager_ == nullptr) {
        return;
    }
    rhi::Device& device = manager_->device_;
    for (const auto& [key, texture] : textures_) {
        device.destroy_texture(texture);
    }
    for (const auto& [id, transient] : meshes_) {
        for (const rhi::BufferHandle buffer :
             {transient.mesh.vertex_buffer, transient.mesh.index_buffer,
              transient.mesh.attribute_buffer}) {
            if (buffer.valid()) {
                device.destroy_buffer(buffer);
            }
        }
    }
    // Each MaterialInstance returns its device slot.
    materials_.clear();
    textures_.clear();
    meshes_.clear();
    manager_ = nullptr;
}

bool PreviewScope::take_load_budget() noexcept {
    if (manager_->preview_loads_this_frame_ >= AssetManager::kPreviewLoadsPerFrame) {
        return false;
    }
    ++manager_->preview_loads_this_frame_;
    return true;
}

PreviewTexture PreviewScope::texture(core::AssetId id) {
    const TextureKey key{.id = id, .role = TextureRole::Color};
    if (const rhi::Texture* resident = manager_->find_texture(id, key.role)) {
        return {.status = PreviewStatus::Ready, .detail = {}, .texture = *resident};
    }
    if (const auto it = textures_.find(key); it != textures_.end()) {
        return {.status = PreviewStatus::Ready, .detail = {}, .texture = it->second};
    }
    const std::uint32_t free_textures = manager_->device_.free_texture_slots();
    if (!leaves_reserve(free_textures, 1, AssetManager::kPreviewTextureReserve)) {
        std::string detail = "the texture capacity leaves no spare slot (" +
                             std::to_string(free_textures) + " free, " +
                             std::to_string(AssetManager::kPreviewTextureReserve) +
                             " are kept for the scene)";
        manager_->report_preview_failure(id, detail);
        return {.status = PreviewStatus::Failed, .detail = std::move(detail), .texture = {}};
    }
    if (!take_load_budget()) {
        return {.status = PreviewStatus::Deferred, .detail = {}, .texture = {}};
    }

    AssetManager::TextureLoad load = manager_->load_texture(id, key.role);
    if (!load.result.ok()) {
        manager_->report_preview_failure(id, load.result.detail);
        return {.status = PreviewStatus::Failed,
                .detail = std::move(load.result.detail),
                .texture = {}};
    }
    textures_.emplace(key, load.texture);
    manager_->reported_previews_.erase(id);
    return {.status = PreviewStatus::Ready, .detail = {}, .texture = load.texture};
}

PreviewTexture PreviewScope::environment(core::AssetId id) {
    // Keyed like a colour texture: an id is never both an environment and a texture.
    const TextureKey key{.id = id, .role = TextureRole::Color};
    if (const auto it = textures_.find(key); it != textures_.end()) {
        return {.status = PreviewStatus::Ready, .detail = {}, .texture = it->second};
    }
    const std::uint32_t free_textures = manager_->device_.free_texture_slots();
    if (!leaves_reserve(free_textures, 1, AssetManager::kPreviewTextureReserve)) {
        std::string detail = "the texture capacity leaves no spare slot (" +
                             std::to_string(free_textures) + " free, " +
                             std::to_string(AssetManager::kPreviewTextureReserve) +
                             " are kept for the scene)";
        manager_->report_preview_failure(id, detail);
        return {.status = PreviewStatus::Failed, .detail = std::move(detail), .texture = {}};
    }
    if (!take_load_budget()) {
        return {.status = PreviewStatus::Deferred, .detail = {}, .texture = {}};
    }

    AssetManager::TextureLoad load = manager_->load_environment_thumbnail(id);
    if (!load.result.ok()) {
        manager_->report_preview_failure(id, load.result.detail);
        return {.status = PreviewStatus::Failed,
                .detail = std::move(load.result.detail),
                .texture = {}};
    }
    textures_.emplace(key, load.texture);
    manager_->reported_previews_.erase(id);
    return {.status = PreviewStatus::Ready, .detail = {}, .texture = load.texture};
}

std::uint32_t PreviewScope::slot_texture_index(core::AssetId material, TextureSlot slot,
                                               core::AssetId texture) {
    if (texture.is_null()) {
        return rhi::kInvalidBindlessIndex;
    }
    const TextureKey key{.id = texture, .role = role_of(slot)};
    if (const rhi::Texture* resident = manager_->find_texture(texture, key.role)) {
        return resident->bindless_index;
    }
    if (const auto it = textures_.find(key); it != textures_.end()) {
        return it->second.bindless_index;
    }
    // material() checked the headroom for every slot; this keeps the reserve if it ever changes.
    if (!leaves_reserve(manager_->device_.free_texture_slots(), 1,
                        AssetManager::kPreviewTextureReserve)) {
        return rhi::kInvalidBindlessIndex;
    }

    AssetManager::TextureLoad load = manager_->load_texture(texture, key.role);
    if (!load.result.ok()) {
        manager_->report_unusable_texture(material, slot, texture, load.result.detail);
        return rhi::kInvalidBindlessIndex;
    }
    textures_.emplace(key, load.texture);
    return load.texture.bindless_index;
}

PreviewMaterial PreviewScope::material(core::AssetId id) {
    if (const ResidentMaterial* resident = manager_->find_material(id)) {
        return {.status = PreviewStatus::Ready,
                .detail = {},
                .material_index = resident->instance.material_index(),
                .alpha_masked = resident->asset.alpha_mode == AlphaMode::Mask,
                .double_sided = resident->asset.double_sided};
    }
    if (const auto it = materials_.find(id); it != materials_.end()) {
        return {.status = PreviewStatus::Ready,
                .detail = {},
                .material_index = it->second.instance.material_index(),
                .alpha_masked = it->second.asset.alpha_mode == AlphaMode::Mask,
                .double_sided = it->second.asset.double_sided};
    }
    const std::uint32_t free_materials = manager_->device_.free_material_slots();
    const std::uint32_t free_textures = manager_->device_.free_texture_slots();
    if (!leaves_reserve(free_materials, 1, AssetManager::kPreviewMaterialReserve) ||
        !leaves_reserve(free_textures, kTextureSlotCount, AssetManager::kPreviewTextureReserve)) {
        std::string detail = "the material or texture capacity leaves no spare slot (" +
                             std::to_string(free_materials) + " material and " +
                             std::to_string(free_textures) + " texture slots free; " +
                             std::to_string(AssetManager::kPreviewMaterialReserve) + " and " +
                             std::to_string(AssetManager::kPreviewTextureReserve) +
                             " are kept for the scene)";
        manager_->report_preview_failure(id, detail);
        return {.status = PreviewStatus::Failed,
                .detail = std::move(detail),
                .material_index = rhi::kInvalidBindlessIndex};
    }
    if (!take_load_budget()) {
        return {.status = PreviewStatus::Deferred,
                .detail = {},
                .material_index = rhi::kInvalidBindlessIndex};
    }

    AssetManager::MaterialLoad load =
        manager_->load_material(id, [this, id](TextureSlot slot, core::AssetId texture) {
            return slot_texture_index(id, slot, texture);
        });
    if (!load.material) {
        manager_->report_preview_failure(id, load.result.detail);
        return {.status = PreviewStatus::Failed,
                .detail = std::move(load.result.detail),
                .material_index = rhi::kInvalidBindlessIndex};
    }
    const std::uint32_t index = load.material->instance.material_index();
    const bool alpha_masked = load.material->asset.alpha_mode == AlphaMode::Mask;
    const bool double_sided = load.material->asset.double_sided;
    materials_.emplace(id, std::move(*load.material));
    manager_->reported_previews_.erase(id);
    return {.status = PreviewStatus::Ready,
            .detail = {},
            .material_index = index,
            .alpha_masked = alpha_masked,
            .double_sided = double_sided};
}

PreviewMesh PreviewScope::mesh(core::AssetId id) {
    if (const MeshAsset* resident = manager_->find(id)) {
        return {.status = PreviewStatus::Ready,
                .detail = {},
                .mesh = resident,
                .nodes = manager_->find_nodes(id)};
    }
    if (const auto it = meshes_.find(id); it != meshes_.end()) {
        return {.status = PreviewStatus::Ready,
                .detail = {},
                .mesh = &it->second.mesh,
                .nodes = &it->second.nodes};
    }
    if (!take_load_budget()) {
        return {.status = PreviewStatus::Deferred, .detail = {}, .mesh = nullptr, .nodes = nullptr};
    }

    AssetManager::ModelLoad load = manager_->load_model(id);
    if (!load.model) {
        manager_->report_preview_failure(id, load.result.detail);
        return {.status = PreviewStatus::Failed,
                .detail = std::move(load.result.detail),
                .mesh = nullptr,
                .nodes = nullptr};
    }
    const auto [it, inserted] =
        meshes_.emplace(id, TransientMesh{.mesh = std::move(load.model->mesh),
                                          .nodes = std::move(load.model->nodes)});
    manager_->reported_previews_.erase(id);
    return {.status = PreviewStatus::Ready,
            .detail = {},
            .mesh = &it->second.mesh,
            .nodes = &it->second.nodes};
}

} // namespace aurore::assets
