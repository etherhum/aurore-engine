// The editor's terrain feed (0037:T002 and T002a): which terrain it draws, when it rebuilds the
// chunk meshes, the weight map and the layer textures, and what it hands the renderer.

#include <aurore/assets/texture_asset.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/terrain_data.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "../editor/terrain_feed.hpp"
#include "counting_device.hpp"

using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::Registry;
using aurore::world::Terrain;
using aurore::world::Transform;

using aurore::editor::TerrainFeed;
using aurore::editor::ViewMode;
namespace procedural = aurore::procedural;
namespace world = aurore::world;
namespace scene_renderer = aurore::scene_renderer;

namespace {

// 129 samples: 2 x 2 chunks.
Terrain small_terrain() {
    Terrain settings{};
    settings.sample_count = 129;
    settings.spacing = 1.0F;
    settings.height_scale = 20.0F;
    settings.generator.seed = 3;
    settings.generator.octaves = 3;
    settings.generator.wavelength_meters = 32.0F;
    return procedural::make_generated_terrain(settings);
}

Entity add_terrain(Registry& registry, Vec3 translation, Terrain terrain) {
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity, Transform{.position = translation});
    registry.emplace<Terrain>(entity, std::move(terrain));
    return entity;
}

constexpr std::size_t kChunks = 4;
// Two vertex streams per chunk and level, one index buffer per level.
constexpr std::size_t kBuffers =
    (kChunks * scene_renderer::kTerrainLodLevels * 2) + scene_renderer::kTerrainLodLevels;

} // namespace

TEST_CASE("the terrain feed builds every chunk at every level and describes the frame's terrain",
          "[editor][terrain]") {
    aurore::test::CountingDevice device;
    Registry registry;
    TerrainFeed feed(device);

    feed.update(registry, {});
    CHECK(feed.input(ViewMode::Lit) == nullptr);
    CHECK(device.live_buffers() == 0);

    const Terrain terrain = small_terrain();
    const Entity entity = add_terrain(registry, Vec3{10.0F, 2.0F, -4.0F}, terrain);
    feed.update(registry, {});
    CHECK(feed.entity() == entity);
    CHECK(feed.builds() == 1);
    CHECK(device.live_buffers() == kBuffers);

    const scene_renderer::TerrainInput* input = feed.input(ViewMode::Lit);
    REQUIRE(input != nullptr);
    REQUIRE(input->chunks.size() == kChunks);
    CHECK(scene_renderer::is_drawable(*input));
    CHECK(input->translation == Vec3{10.0F, 2.0F, -4.0F});
    CHECK(input->entity_index == entity.index);
    CHECK(input->entity_generation == entity.generation);
    CHECK(input->material.weight_texture == feed.weight_texture().bindless_index);
    CHECK(input->material.sample_count == terrain.sample_count);
    CHECK(input->flags == aurore::editor::instance_flags(ViewMode::Lit));
    CHECK(input->casts_shadow);
    CHECK(feed.input(ViewMode::Unlit)->flags == aurore::editor::instance_flags(ViewMode::Unlit));

    // Chunk (1, 0) at level 1 matches world::build_terrain_chunk: 16 B vertices of position and
    // morph height, the 36 B attribute stream, the level's shared indices and bounds covering
    // every level.
    const world::TerrainChunkMesh mesh = world::build_terrain_chunk(terrain, 1, 0, 1);
    const scene_renderer::TerrainChunk& chunk = input->chunks[1];
    const std::vector<float> vertices = device.read_as<float>(chunk.lods[1].vertex_buffer);
    const std::size_t vertex_count = mesh.morph_heights.size();
    REQUIRE(vertices.size() == vertex_count * 4);
    for (std::size_t v = 0; v < vertex_count; ++v) {
        CHECK(vertices[(v * 4) + 0] == mesh.positions[(v * 3) + 0]);
        CHECK(vertices[(v * 4) + 1] == mesh.positions[(v * 3) + 1]);
        CHECK(vertices[(v * 4) + 2] == mesh.positions[(v * 3) + 2]);
        CHECK(vertices[(v * 4) + 3] == mesh.morph_heights[v]);
    }
    CHECK(device.read_as<float>(chunk.lods[1].attribute_buffer) == mesh.attributes);
    CHECK(device.read_as<std::uint32_t>(input->index_buffers[1]) == mesh.indices);
    CHECK(input->index_counts[1] == mesh.indices.size());
    for (std::uint32_t lod = 0; lod < scene_renderer::kTerrainLodLevels; ++lod) {
        const world::TerrainChunkMesh level = world::build_terrain_chunk(terrain, 1, 0, lod);
        CHECK(chunk.bounds_min.x <= level.bounds_min.x);
        CHECK(chunk.bounds_min.y <= level.bounds_min.y);
        CHECK(chunk.bounds_max.y >= level.bounds_max.y);
        CHECK(chunk.bounds_max.z >= level.bounds_max.z);
    }
}

TEST_CASE("the terrain feed rebuilds only when the terrain's geometry changes",
          "[editor][terrain]") {
    aurore::test::CountingDevice device;
    Registry registry;
    TerrainFeed feed(device);
    const Entity entity = add_terrain(registry, Vec3{0.0F}, small_terrain());
    feed.update(registry, {});
    REQUIRE(feed.builds() == 1);
    const std::size_t created = device.buffers_created();

    // Unchanged, moved, or repainted (weights are not geometry): no rebuild, the move is followed;
    // the repaint replaces the weight map only.
    const std::size_t textures = device.textures_created();
    feed.update(registry, {});
    registry.get<Transform>(entity).position = Vec3{5.0F, 1.0F, 0.0F};
    registry.get<Terrain>(entity).weights[0] ^= 1U;
    feed.update(registry, {});
    CHECK(feed.builds() == 1);
    CHECK(device.buffers_created() == created);
    CHECK(device.textures_created() == textures + 1);
    CHECK(device.live_textures() == 1);
    CHECK(feed.input(ViewMode::Lit)->translation == Vec3{5.0F, 1.0F, 0.0F});

    // A sculpted height rebuilds only the chunks it touches (0037:T003a): sample (100, 0) is in
    // chunk (1, 0) alone, its neighbours too. The new chunk matches a fresh build and its old
    // buffers are released.
    const aurore::rhi::BufferHandle old_vertices =
        feed.input(ViewMode::Lit)->chunks[1].lods[0].vertex_buffer;
    const aurore::rhi::BufferHandle kept_vertices =
        feed.input(ViewMode::Lit)->chunks[0].lods[0].vertex_buffer;
    registry.get<Terrain>(entity).heights[100] += 100;
    feed.update(registry, {});
    CHECK(feed.builds() == 1);
    CHECK(feed.chunk_rebuilds() == 1);
    CHECK(device.live_buffers() == kBuffers);
    const scene_renderer::TerrainInput* sculpted = feed.input(ViewMode::Lit);
    CHECK(sculpted->chunks[0].lods[0].vertex_buffer == kept_vertices);
    CHECK(sculpted->chunks[1].lods[0].vertex_buffer != old_vertices);
    const world::TerrainChunkMesh rebuilt =
        world::build_terrain_chunk(registry.get<Terrain>(entity), 1, 0, 0);
    CHECK(device.read_as<float>(sculpted->chunks[1].lods[0].attribute_buffer) ==
          rebuilt.attributes);
    // A height on the shared edge of four chunks (sample (64, 64)) rebuilds all four.
    registry.get<Terrain>(entity).heights[(64 * 129) + 64] += 100;
    feed.update(registry, {});
    CHECK(feed.chunk_rebuilds() == 5);
    CHECK(feed.builds() == 1);
    // A new height scale rebuilds everything and releases the old meshes.
    registry.get<Terrain>(entity).height_scale = 30.0F;
    feed.update(registry, {});
    CHECK(feed.builds() == 2);
    CHECK(device.live_buffers() == kBuffers);
    CHECK(device.invalid_destroys() == 0);
    // A geometry change keeps the weight map of the same entity.
    CHECK(device.textures_created() == textures + 1);

    // Removing the terrain releases everything.
    registry.remove<Terrain>(entity);
    feed.update(registry, {});
    CHECK(feed.entity() == aurore::ecs::kNullEntity);
    CHECK(feed.input(ViewMode::Lit) == nullptr);
    CHECK(device.live_buffers() == 0);
    CHECK(device.live_textures() == 0);
}

TEST_CASE("the terrain feed draws the colliding terrain only", "[editor][terrain]") {
    aurore::test::CountingDevice device;
    Registry registry;

    SECTION("a second terrain is ignored") {
        TerrainFeed feed(device);
        const Entity first = add_terrain(registry, Vec3{0.0F}, small_terrain());
        add_terrain(registry, Vec3{500.0F, 0.0F, 0.0F}, small_terrain());
        feed.update(registry, {});
        CHECK(feed.entity() == first);
        CHECK(device.live_buffers() == kBuffers);
    }
    SECTION("a child terrain or invalid data is not drawn") {
        TerrainFeed feed(device);
        const Entity entity = add_terrain(registry, Vec3{0.0F}, small_terrain());
        const Entity parent = registry.create();
        registry.emplace<world::Parent>(entity, world::Parent{.parent = parent});
        feed.update(registry, {});
        CHECK(feed.input(ViewMode::Lit) == nullptr);
        registry.remove<world::Parent>(entity);
        registry.get<Terrain>(entity).heights.pop_back();
        feed.update(registry, {});
        CHECK(feed.input(ViewMode::Lit) == nullptr);
        CHECK(device.live_buffers() == 0);
    }
    SECTION("the destructor releases the meshes") {
        {
            TerrainFeed feed(device);
            add_terrain(registry, Vec3{0.0F}, small_terrain());
            feed.update(registry, {});
            CHECK(device.live_buffers() == kBuffers);
            CHECK(device.live_textures() == 1);
        }
        CHECK(device.live_buffers() == 0);
        CHECK(device.live_textures() == 0);
    }
}

TEST_CASE("a failed upload leaves the terrain undrawn and leaks nothing", "[editor][terrain]") {
    aurore::test::CountingDevice device;
    Registry registry;
    TerrainFeed feed(device);
    add_terrain(registry, Vec3{0.0F}, small_terrain());
    device.fail_creation_at(7);
    feed.update(registry, {});
    CHECK(feed.input(ViewMode::Lit) == nullptr);
    CHECK(device.live_buffers() == 0);
    CHECK(feed.builds() == 0);

    // Not retried while the geometry is unchanged; retried after a change.
    const std::size_t created = device.buffers_created();
    feed.update(registry, {});
    CHECK(device.buffers_created() == created);
    registry.get<Terrain>(feed.entity()).heights[0] += 1;
    feed.update(registry, {});
    CHECK(feed.builds() == 1);
    CHECK(feed.input(ViewMode::Lit) != nullptr);
}

TEST_CASE("the terrain feed uploads the weight map as a linear texture with mips",
          "[editor][terrain]") {
    aurore::test::CountingDevice device;
    Registry registry;
    TerrainFeed feed(device);
    const Entity entity = add_terrain(registry, Vec3{0.0F}, small_terrain());
    feed.update(registry, {});

    REQUIRE(feed.weight_texture().valid());
    const aurore::rhi::TextureDesc* desc = device.texture_desc(feed.weight_texture());
    REQUIRE(desc != nullptr);
    CHECK(desc->width == 129);
    CHECK(desc->height == 129);
    CHECK(desc->format == aurore::rhi::Format::R8G8B8A8_UNORM);
    CHECK(desc->generate_mips);
    CHECK(feed.material().weight_texture == feed.weight_texture().bindless_index);
    CHECK(feed.material().sample_count == 129);

    // Unchanged weights upload nothing; a repaint replaces the texture and frees the old one.
    feed.update(registry, {});
    CHECK(device.textures_created() == 1);
    registry.get<Terrain>(entity).weights[4] ^= 1U;
    feed.update(registry, {});
    CHECK(device.textures_created() == 2);
    CHECK(device.textures_destroyed() == 1);
    CHECK(device.live_textures() == 1);
    CHECK(feed.input(ViewMode::Lit)->material.weight_texture ==
          feed.weight_texture().bindless_index);
}

TEST_CASE("a refused weight map shades the first layer and is not retried until a change",
          "[editor][terrain]") {
    aurore::test::CountingDevice device;
    device.set_texture_capacity(0);
    Registry registry;
    TerrainFeed feed(device);
    const Entity entity = add_terrain(registry, Vec3{0.0F}, small_terrain());
    feed.update(registry, {});
    feed.update(registry, {});
    CHECK_FALSE(feed.weight_texture().valid());
    CHECK(feed.material().weight_texture == scene_renderer::kNoTexture);
    REQUIRE(feed.input(ViewMode::Lit) != nullptr);
    CHECK(feed.input(ViewMode::Lit)->material.weight_texture == scene_renderer::kNoTexture);

    device.set_texture_capacity(16);
    feed.update(registry, {});
    CHECK_FALSE(feed.weight_texture().valid());
    registry.get<Terrain>(entity).weights[0] ^= 1U;
    feed.update(registry, {});
    CHECK(feed.weight_texture().valid());
}

TEST_CASE("a throwing weight map upload leaves no destroyed handle behind", "[editor][terrain]") {
    aurore::test::CountingDevice device;
    Registry registry;
    TerrainFeed feed(device);
    const Entity entity = add_terrain(registry, Vec3{0.0F}, small_terrain());
    feed.update(registry, {});
    REQUIRE(feed.weight_texture().valid());

    // The repaint's upload throws: the old texture is freed once and forgotten, the feed shades
    // the first layer, and nothing escapes update().
    device.throw_texture_creation(true);
    registry.get<Terrain>(entity).weights[4] ^= 1U;
    CHECK_NOTHROW(feed.update(registry, {}));
    CHECK_FALSE(feed.weight_texture().valid());
    CHECK(feed.material().weight_texture == scene_renderer::kNoTexture);
    CHECK(device.textures_destroyed() == 1);

    // Removing the terrain releases nothing twice.
    device.throw_texture_creation(false);
    registry.destroy(entity);
    feed.update(registry, {});
    CHECK(device.invalid_destroys() == 0);
    CHECK(device.live_textures() == 0);
}

TEST_CASE("the terrain feed asks for the layers' textures every update", "[editor][terrain]") {
    using aurore::assets::TextureRole;
    using aurore::core::AssetId;
    aurore::test::CountingDevice device;
    Registry registry;
    TerrainFeed feed(device);

    // A resolver that hands out indices 100, 101, ... per (id, role) and records every call.
    std::map<std::pair<std::string, TextureRole>, std::uint32_t> resolved;
    std::size_t calls = 0;
    const aurore::editor::TerrainTextureResolver resolver = [&](AssetId id, TextureRole role) {
        ++calls;
        CHECK_FALSE(id.is_null());
        const auto key = std::make_pair(id.to_string(), role);
        const auto it = resolved.find(key);
        if (it != resolved.end()) {
            return it->second;
        }
        const std::uint32_t index = 100U + static_cast<std::uint32_t>(resolved.size());
        resolved.emplace(key, index);
        return index;
    };

    Terrain terrain = small_terrain();
    const AssetId rock_color = AssetId::generate();
    const AssetId rock_normal = AssetId::generate();
    terrain.layers[aurore::world::kTerrainRockLayer].base_color = rock_color;
    terrain.layers[aurore::world::kTerrainRockLayer].normal = rock_normal;
    terrain.layers[aurore::world::kTerrainRockLayer].tiling_meters = 6.0F;
    terrain.layers[aurore::world::kTerrainRockLayer].blend_contrast = 0.8F;
    terrain.layers[aurore::world::kTerrainRockLayer].triplanar = true;
    const Entity entity = add_terrain(registry, Vec3{0.0F}, terrain);
    feed.update(registry, resolver);

    // Only the non-null ids are resolved: colour maps as sRGB colour, the others as data.
    CHECK(calls == 2);
    CHECK(resolved.contains({rock_color.to_string(), TextureRole::Color}));
    CHECK(resolved.contains({rock_normal.to_string(), TextureRole::Data}));
    const scene_renderer::TerrainLayerInput& rock =
        feed.material().layers[aurore::world::kTerrainRockLayer];
    CHECK(rock.base_color_texture == resolved.at({rock_color.to_string(), TextureRole::Color}));
    CHECK(rock.normal_texture == resolved.at({rock_normal.to_string(), TextureRole::Data}));
    CHECK(rock.roughness_texture == scene_renderer::kNoTexture);
    CHECK(rock.height_texture == scene_renderer::kNoTexture);
    CHECK(rock.tiling_meters == 6.0F);
    CHECK(rock.blend_contrast == 0.8F);
    CHECK(rock.triplanar);
    const scene_renderer::TerrainLayerInput& dirt =
        feed.material().layers[aurore::world::kTerrainDirtLayer];
    CHECK(dirt.base_color_texture == scene_renderer::kNoTexture);
    CHECK_FALSE(dirt.triplanar);

    // A texture that was still loading is used as soon as the resolver has it.
    feed.update(registry, [](AssetId, TextureRole) { return scene_renderer::kNoTexture; });
    CHECK(rock.base_color_texture == scene_renderer::kNoTexture);
    feed.update(registry, resolver);
    CHECK(rock.base_color_texture == resolved.at({rock_color.to_string(), TextureRole::Color}));
    CHECK(calls == 4);

    // A layer edit is seen at once; a map that does not resolve keeps its neutral value.
    registry.get<Terrain>(entity).layers[aurore::world::kTerrainGrassLayer].height =
        AssetId::generate();
    feed.update(registry, [&](AssetId id, TextureRole role) {
        return role == TextureRole::Data && id != rock_normal ? scene_renderer::kNoTexture
                                                              : resolver(id, role);
    });
    CHECK(feed.material().layers[aurore::world::kTerrainGrassLayer].height_texture ==
          scene_renderer::kNoTexture);
    CHECK(feed.input(ViewMode::Lit)
              ->material.layers[aurore::world::kTerrainRockLayer]
              .normal_texture == rock.normal_texture);
}