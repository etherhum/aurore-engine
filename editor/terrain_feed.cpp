#include "terrain_feed.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>

#include <algorithm>
#include <cstddef>
#include <exception>
#include <glm/common.hpp>
#include <span>
#include <vector>

namespace aurore::editor {

TerrainFeed::TerrainFeed(rhi::Device& device) : device_(device) {}

TerrainFeed::~TerrainFeed() {
    release();
}

void TerrainFeed::release_meshes() noexcept {
    for (const rhi::BufferHandle buffer : buffers_) {
        device_.destroy_buffer(buffer);
    }
    buffers_.clear();
    chunks_.clear();
    index_buffers_ = {};
    index_counts_ = {};
}

void TerrainFeed::release_material() noexcept {
    if (weight_texture_.valid()) {
        device_.destroy_texture(weight_texture_);
    }
    weight_texture_ = {};
    weights_.clear();
    weights_known_ = false;
    layers_ = {};
    layers_known_ = false;
    material_ = {};
}

void TerrainFeed::release() noexcept {
    release_meshes();
    release_material();
    entity_ = ecs::kNullEntity;
    sample_count_ = 0;
    spacing_ = 0.0F;
    height_scale_ = 0.0F;
    heights_.clear();
}

rhi::BufferHandle TerrainFeed::upload(rhi::BufferUsage usage, const void* data, std::size_t size) {
    const rhi::BufferHandle buffer = device_.create_buffer(rhi::BufferDesc{
        .size = size,
        .usage = usage | rhi::BufferUsage::TransferDst,
        .memory = rhi::MemoryUsage::GpuOnly,
    });
    buffers_.push_back(buffer);
    device_.upload_buffer_data(buffer, 0, data, size);
    return buffer;
}

scene_renderer::TerrainChunk TerrainFeed::build_chunk(const world::Terrain& terrain,
                                                      std::uint32_t chunk_x, std::uint32_t chunk_z,
                                                      bool with_indices) {
    scene_renderer::TerrainChunk chunk{};
    std::vector<float> vertices;
    for (std::uint32_t lod = 0; lod < scene_renderer::kTerrainLodLevels; ++lod) {
        const world::TerrainChunkMesh mesh =
            world::build_terrain_chunk(terrain, chunk_x, chunk_z, lod);
        const std::size_t vertex_count = mesh.morph_heights.size();
        // Stream 0: local xyz, then the height on the next coarser level (16 B).
        vertices.resize(vertex_count * 4);
        for (std::size_t v = 0; v < vertex_count; ++v) {
            vertices[(v * 4) + 0] = mesh.positions[(v * 3) + 0];
            vertices[(v * 4) + 1] = mesh.positions[(v * 3) + 1];
            vertices[(v * 4) + 2] = mesh.positions[(v * 3) + 2];
            vertices[(v * 4) + 3] = mesh.morph_heights[v];
        }
        chunk.lods[lod].vertex_buffer = upload(rhi::BufferUsage::VertexBuffer, vertices.data(),
                                               vertices.size() * sizeof(float));
        chunk.lods[lod].attribute_buffer =
            upload(rhi::BufferUsage::VertexBuffer, mesh.attributes.data(),
                   mesh.attributes.size() * sizeof(float));
        if (lod == 0) {
            chunk.bounds_min = mesh.bounds_min;
            chunk.bounds_max = mesh.bounds_max;
        } else {
            chunk.bounds_min = glm::min(chunk.bounds_min, mesh.bounds_min);
            chunk.bounds_max = glm::max(chunk.bounds_max, mesh.bounds_max);
        }
        // Every chunk of a level has the same vertex grid, so one index buffer serves all.
        if (with_indices) {
            index_buffers_[lod] = upload(rhi::BufferUsage::IndexBuffer, mesh.indices.data(),
                                         mesh.indices.size() * sizeof(std::uint32_t));
            index_counts_[lod] = static_cast<std::uint32_t>(mesh.indices.size());
        }
    }
    return chunk;
}

void TerrainFeed::build(const world::Terrain& terrain) {
    const std::uint32_t per_side = world::terrain_chunks_per_side(terrain);
    chunks_.assign(static_cast<std::size_t>(per_side) * per_side, scene_renderer::TerrainChunk{});
    // Every buffer is recorded right after its creation; reserved here so recording cannot throw
    // and leak it.
    buffers_.reserve((chunks_.size() * scene_renderer::kTerrainLodLevels * 2) +
                     scene_renderer::kTerrainLodLevels);
    for (std::uint32_t chunk_z = 0; chunk_z < per_side; ++chunk_z) {
        for (std::uint32_t chunk_x = 0; chunk_x < per_side; ++chunk_x) {
            chunks_[(static_cast<std::size_t>(chunk_z) * per_side) + chunk_x] =
                build_chunk(terrain, chunk_x, chunk_z, chunk_x == 0 && chunk_z == 0);
        }
    }
    ++builds_;
}

bool TerrainFeed::rebuild_changed_chunks(const world::Terrain& terrain) {
    const std::size_t n = terrain.sample_count;
    const std::uint32_t per_side = world::terrain_chunks_per_side(terrain);
    if (chunks_.size() != std::size_t{per_side} * per_side || heights_.size() != n * n ||
        terrain.heights.size() != n * n) {
        return false;
    }
    // The changed samples' rectangle, widened by one: a sample's normal reads its neighbours.
    std::size_t x0 = n;
    std::size_t z0 = n;
    std::size_t x1 = 0;
    std::size_t z1 = 0;
    for (std::size_t z = 0; z < n; ++z) {
        for (std::size_t x = 0; x < n; ++x) {
            if (terrain.heights[(z * n) + x] != heights_[(z * n) + x]) {
                x0 = std::min(x0, x);
                z0 = std::min(z0, z);
                x1 = std::max(x1, x);
                z1 = std::max(z1, z);
            }
        }
    }
    if (x0 > x1) {
        return true;
    }
    x0 = x0 > 0 ? x0 - 1 : 0;
    z0 = z0 > 0 ? z0 - 1 : 0;
    x1 = std::min(x1 + 1, n - 1);
    z1 = std::min(z1 + 1, n - 1);
    // Chunk c covers samples [c * quads, (c + 1) * quads], so a shared edge sample is in both.
    constexpr std::size_t quads = world::kTerrainChunkQuads;
    const auto first = [](std::size_t sample) { return sample > 0 ? (sample - 1) / quads : 0; };
    const auto last = [per_side](std::size_t sample) {
        return std::min<std::size_t>(sample / quads, per_side - 1);
    };
    std::vector<rhi::BufferHandle> old_buffers;
    for (std::size_t cz = first(z0); cz <= last(z1); ++cz) {
        for (std::size_t cx = first(x0); cx <= last(x1); ++cx) {
            buffers_.reserve(buffers_.size() + (scene_renderer::kTerrainLodLevels * 2));
            scene_renderer::TerrainChunk& chunk = chunks_[(cz * per_side) + cx];
            const scene_renderer::TerrainChunk rebuilt = build_chunk(
                terrain, static_cast<std::uint32_t>(cx), static_cast<std::uint32_t>(cz), false);
            for (const scene_renderer::TerrainLodMesh& lod : chunk.lods) {
                old_buffers.push_back(lod.vertex_buffer);
                old_buffers.push_back(lod.attribute_buffer);
            }
            chunk = rebuilt;
            ++chunk_rebuilds_;
        }
    }
    for (const rhi::BufferHandle buffer : old_buffers) {
        device_.destroy_buffer(buffer);
    }
    std::erase_if(buffers_, [&old_buffers](rhi::BufferHandle buffer) {
        return std::ranges::find(old_buffers, buffer) != old_buffers.end();
    });
    heights_ = terrain.heights;
    return true;
}

void TerrainFeed::update_weights(const world::Terrain& terrain) {
    if (weights_known_ && terrain.weights == weights_) {
        return;
    }
    // Remembered even when the upload fails, so a refusal is logged once, not every frame.
    weights_ = terrain.weights;
    weights_known_ = true;
    if (weight_texture_.valid()) {
        device_.destroy_texture(weight_texture_);
    }
    // Forgotten before the new upload, so a throwing upload never leaves a destroyed handle.
    weight_texture_ = {};
    material_.weight_texture = scene_renderer::kNoTexture;
    try {
        weight_texture_ =
            device_.create_texture(rhi::TextureDesc{.width = terrain.sample_count,
                                                    .height = terrain.sample_count,
                                                    .format = rhi::Format::R8G8B8A8_UNORM,
                                                    .generate_mips = true},
                                   std::as_bytes(std::span(terrain.weights)));
    } catch (const std::exception& e) {
        AURORE_LOG_WARN("Editor", "Cannot upload the terrain's weight map: {}", e.what());
        weight_texture_ = {};
    }
    if (!weight_texture_.valid()) {
        AURORE_LOG_WARN("Editor",
                        "Cannot upload the terrain's weight map; it shades with its first layer");
    }
    material_.weight_texture =
        weight_texture_.valid() ? weight_texture_.bindless_index : scene_renderer::kNoTexture;
    material_.sample_count = terrain.sample_count;
}

void TerrainFeed::update_layers(const world::Terrain& terrain,
                                const TerrainTextureResolver& resolver) {
    if (layers_known_ && terrain.layers == layers_) {
        return;
    }
    layers_ = terrain.layers;
    layers_known_ = true;
    const auto resolve = [&resolver](core::AssetId id, assets::TextureRole role) {
        return id.is_null() || !resolver ? scene_renderer::kNoTexture : resolver(id, role);
    };
    for (std::size_t i = 0; i < world::kTerrainLayerCount; ++i) {
        const world::TerrainLayer& layer = terrain.layers[i];
        material_.layers[i] = scene_renderer::TerrainLayerInput{
            .base_color_texture = resolve(layer.base_color, assets::TextureRole::Color),
            .normal_texture = resolve(layer.normal, assets::TextureRole::Data),
            .roughness_texture = resolve(layer.roughness, assets::TextureRole::Data),
            .height_texture = resolve(layer.height, assets::TextureRole::Data),
            .tiling_meters = layer.tiling_meters,
            .blend_contrast = layer.blend_contrast,
            .triplanar = layer.triplanar,
        };
    }
}

void TerrainFeed::update(ecs::Registry& registry, const TerrainTextureResolver& resolver) {
    const world::TerrainChoice choice = world::choose_terrain(registry);
    if (choice.ignored != warned_ignored_) {
        if (choice.ignored > 0) {
            AURORE_LOG_WARN("Editor",
                            "The scene has {} more terrain(s); only the first one is drawn and "
                            "collides (ADR-0035)",
                            choice.ignored);
        }
        warned_ignored_ = choice.ignored;
    }

    const std::optional<ecs::Entity> drawn = world::colliding_terrain(registry);
    const bool undrawn = choice.found && !drawn;
    if (undrawn && !warned_undrawn_) {
        AURORE_LOG_WARN("Editor",
                        "The scene's terrain is not drawn: it must be a root entity with a finite "
                        "position and valid data");
    }
    warned_undrawn_ = undrawn;

    if (!drawn) {
        release();
        return;
    }

    const world::Terrain& terrain = registry.get<world::Terrain>(*drawn);
    translation_ = registry.get<world::Transform>(*drawn).position;
    const bool same_shape = *drawn == entity_ && terrain.sample_count == sample_count_ &&
                            terrain.spacing == spacing_ && terrain.height_scale == height_scale_;
    if (same_shape && terrain.heights == heights_) {
        update_weights(terrain);
        update_layers(terrain, resolver);
        return;
    }
    // Only heights changed (a sculpt stroke, its undo): rebuild the chunks they touch.
    if (same_shape && !chunks_.empty()) {
        try {
            if (rebuild_changed_chunks(terrain)) {
                update_weights(terrain);
                update_layers(terrain, resolver);
                return;
            }
        } catch (const std::exception& e) {
            AURORE_LOG_WARN("Editor", "Cannot rebuild the terrain's changed chunks: {}", e.what());
        }
    }
    // The geometry is remembered even when the build fails, so a failure is not retried (and
    // logged) every frame, only after the next change. The material is kept while the entity is.
    if (*drawn == entity_) {
        release_meshes();
    } else {
        release();
    }
    entity_ = *drawn;
    sample_count_ = terrain.sample_count;
    spacing_ = terrain.spacing;
    height_scale_ = terrain.height_scale;
    heights_ = terrain.heights;
    try {
        build(terrain);
    } catch (const std::exception& e) {
        AURORE_LOG_WARN("Editor", "Cannot build the terrain's meshes: {}", e.what());
        release_meshes();
    }
    update_weights(terrain);
    update_layers(terrain, resolver);
}

const scene_renderer::TerrainInput* TerrainFeed::input(ViewMode mode) {
    if (chunks_.empty()) {
        return nullptr;
    }
    frame_input_ = scene_renderer::TerrainInput{
        .chunks = chunks_,
        .index_buffers = index_buffers_,
        .index_counts = index_counts_,
        .translation = translation_,
        .color = {1.0F, 1.0F, 1.0F, 1.0F},
        .entity_index = entity_.index,
        .entity_generation = entity_.generation,
        .flags = instance_flags(mode),
        .casts_shadow = true,
        .material = material_,
    };
    return &frame_input_;
}

} // namespace aurore::editor
