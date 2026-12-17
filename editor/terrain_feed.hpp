#pragma once

// ImGui-free editor-to-renderer translation of the scene's terrain (ADR-0035 sections 1, 2 and 6,
// 0037:T002 and T002a): the GPU chunk meshes, the weight map and the layer textures of the one
// terrain a scene draws, and the frame's scene_renderer::TerrainInput.

#include <aurore/assets/texture_asset.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/world/terrain_data.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "scene_draws.hpp"

namespace aurore::editor {

// Makes a texture asset resident in a role and returns its bindless index, or
// scene_renderer::kNoTexture when it cannot (the editor's is AssetManager::resolve_texture then
// find_texture). Never called with a null id.
using TerrainTextureResolver =
    std::function<std::uint32_t(core::AssetId id, assets::TextureRole role)>;

// Owns the chunk meshes of the drawn terrain: world::colliding_terrain, the same terrain Play
// collides with, so what is drawn is what the character stands on (a root entity with valid data;
// the first terrain in entity order, ADR-0035 section 1). Every chunk at every level is built
// (world::build_terrain_chunk) and uploaded when the terrain appears or its geometry changes (its
// entity, sample count, spacing, height scale or heights); the meshes stay until then. A scene with
// other terrains logs one warning naming how many are ignored, and a first terrain that is not
// drawn (a child or invalid data) logs one, each time that situation begins. A build that fails (a
// device error) logs once and leaves the terrain undrawn until its geometry changes.
// The material (0037:T002a): the weight map is uploaded as an RGBA8 linear texture with mips, one
// texel per height sample, when the terrain appears or its weights change (a refused texture logs
// once and shades layer 0 alone until the next change); the layers' texture assets are resolved
// through the resolver when the terrain appears or a layer's asset ids change (a map that does not
// resolve shades with its neutral value until then).
class TerrainFeed {
public:
    explicit TerrainFeed(rhi::Device& device);
    // Destroys the meshes (deferred by the device while frames are in flight).
    ~TerrainFeed();

    TerrainFeed(const TerrainFeed&) = delete;
    TerrainFeed& operator=(const TerrainFeed&) = delete;
    TerrainFeed(TerrainFeed&&) = delete;
    TerrainFeed& operator=(TerrainFeed&&) = delete;

    // Brings the meshes, the weight map and the layer textures in line with `registry` (call once
    // per frame before input()).
    void update(ecs::Registry& registry, const TerrainTextureResolver& resolver);

    // The frame's terrain for a view, or null when the scene draws none. Valid until the next
    // update() or input().
    [[nodiscard]] const scene_renderer::TerrainInput* input(ViewMode mode);

    // The entity whose meshes are held (ecs::kNullEntity when none) and how many times they were
    // built, for tests and diagnostics.
    [[nodiscard]] ecs::Entity entity() const noexcept {
        return entity_;
    }
    [[nodiscard]] std::uint64_t builds() const noexcept {
        return builds_;
    }
    // How many single chunks were rebuilt after a change of heights alone (0037:T003a).
    [[nodiscard]] std::uint64_t chunk_rebuilds() const noexcept {
        return chunk_rebuilds_;
    }
    // The weight map's texture (invalid when none) and the material handed to the renderer.
    [[nodiscard]] const rhi::Texture& weight_texture() const noexcept {
        return weight_texture_;
    }
    [[nodiscard]] const scene_renderer::TerrainMaterial& material() const noexcept {
        return material_;
    }

private:
    // Destroys the meshes; release() also forgets the terrain they were built from.
    void release_meshes() noexcept;
    void release() noexcept;
    void build(const world::Terrain& terrain);
    // One chunk at every level; `with_indices` also makes the levels' shared index buffers.
    [[nodiscard]] scene_renderer::TerrainChunk build_chunk(const world::Terrain& terrain,
                                                           std::uint32_t chunk_x,
                                                           std::uint32_t chunk_z,
                                                           bool with_indices);
    // After a change of heights alone: rebuilds the chunks whose samples or normals changed and
    // remembers the heights. False when the held meshes do not match the terrain's shape.
    bool rebuild_changed_chunks(const world::Terrain& terrain);
    // Uploads the weight map when the weights changed; resolves the layers when their ids changed.
    void update_weights(const world::Terrain& terrain);
    void update_layers(const world::Terrain& terrain, const TerrainTextureResolver& resolver);
    void release_material() noexcept;
    [[nodiscard]] rhi::BufferHandle upload(rhi::BufferUsage usage, const void* data,
                                           std::size_t size);

    rhi::Device& device_;
    ecs::Entity entity_ = ecs::kNullEntity;
    std::uint32_t sample_count_ = 0;
    float spacing_ = 0.0F;
    float height_scale_ = 0.0F;
    std::vector<std::uint16_t> heights_;
    core::Vec3 translation_{0.0F};
    std::vector<scene_renderer::TerrainChunk> chunks_;
    std::vector<rhi::BufferHandle> buffers_; // every buffer created, for release()
    std::array<rhi::BufferHandle, scene_renderer::kTerrainLodLevels> index_buffers_{};
    std::array<std::uint32_t, scene_renderer::kTerrainLodLevels> index_counts_{};
    std::uint64_t builds_ = 0;
    std::uint64_t chunk_rebuilds_ = 0;
    std::vector<std::uint8_t> weights_; // the weights the weight map was made from
    bool weights_known_ = false;
    rhi::Texture weight_texture_{};
    std::array<world::TerrainLayer, world::kTerrainLayerCount> layers_{}; // last resolved
    bool layers_known_ = false;
    scene_renderer::TerrainMaterial material_{};
    std::size_t warned_ignored_ = 0;
    bool warned_undrawn_ = false;
    scene_renderer::TerrainInput frame_input_{};
};

} // namespace aurore::editor
