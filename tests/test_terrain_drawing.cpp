// Terrain drawing (ADR-0035 sections 1 and 6, 0037:T002): the chunk LOD choice, the CDLOD morph
// ranges, culling, the terrain plan and the scene renderer's terrain passes, on the CPU.

#include <aurore/lighting/light_data.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/scene/terrain.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <span>
#include <string>
#include <vector>

#include "counting_device.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

constexpr float kChunkMeters = 64.0F;

// A grid of `side` x `side` chunks of 64 m centred on the origin, heights in [0, 30], with fake
// (valid, distinct) buffer handles.
struct ChunkGrid {
    std::vector<TerrainChunk> chunks;
    std::uint32_t side = 0;
};

ChunkGrid make_grid(std::uint32_t side) {
    ChunkGrid grid;
    grid.side = side;
    const float half = static_cast<float>(side) * kChunkMeters * 0.5F;
    std::uint64_t next_id = 1;
    for (std::uint32_t z = 0; z < side; ++z) {
        for (std::uint32_t x = 0; x < side; ++x) {
            TerrainChunk chunk;
            chunk.bounds_min = {(static_cast<float>(x) * kChunkMeters) - half, 0.0F,
                                (static_cast<float>(z) * kChunkMeters) - half};
            chunk.bounds_max = chunk.bounds_min + core::Vec3{kChunkMeters, 30.0F, kChunkMeters};
            for (TerrainLodMesh& mesh : chunk.lods) {
                mesh.vertex_buffer = rhi::BufferHandle{next_id++};
                mesh.attribute_buffer = rhi::BufferHandle{next_id++};
            }
            grid.chunks.push_back(chunk);
        }
    }
    return grid;
}

TerrainInput make_input(const ChunkGrid& grid) {
    TerrainInput input;
    input.chunks = grid.chunks;
    for (std::uint32_t lod = 0; lod < kTerrainLodLevels; ++lod) {
        input.index_buffers[lod] = rhi::BufferHandle{10000 + lod};
        input.index_counts[lod] = (64U >> lod) * (64U >> lod) * 6U;
    }
    input.entity_index = 7;
    input.entity_generation = 3;
    input.flags = 5;
    return input;
}

// The morph factor the vertex stage computes for a vertex `distance` metres from the camera.
float morph_factor(float distance, TerrainMorphRange range) {
    const float t = (distance - range.start) / std::max(range.end - range.start, 1.0e-3F);
    return std::clamp(t, 0.0F, 1.0F);
}

TerrainMorphRange as_shader_reads(TerrainMorphRange range) {
    const glm::vec2 unpacked = glm::unpackHalf2x16(pack_terrain_morph_range(range));
    return {.start = unpacked.x, .end = unpacked.y};
}

core::Camera camera_at(core::Vec3 position, core::Vec3 target) {
    core::Camera camera;
    camera.position = position;
    camera.target = target;
    camera.aspect = 1.0F;
    camera.near_plane = 0.1F;
    camera.far_plane = 2000.0F;
    return camera;
}

} // namespace

TEST_CASE("the renderer's terrain constants match the scene's chunk meshes", "[terrain][render]") {
    STATIC_REQUIRE(kTerrainLodLevels == scene::kTerrainLodCount);
    STATIC_REQUIRE(kTerrainVertexStride == 4 * sizeof(float));
    STATIC_REQUIRE(scene::kTerrainAttributeFloats * sizeof(float) == kAttributeStride);
    STATIC_REQUIRE(kTerrainMorphStart < kTerrainMorphEnd);
    STATIC_REQUIRE(kTerrainMorphEnd < 1.0F);
}

TEST_CASE("a chunk's level doubles its range per level and stops at the coarsest",
          "[terrain][render]") {
    CHECK(select_terrain_lod(0.0F, 100.0F) == 0);
    CHECK(select_terrain_lod(99.9F, 100.0F) == 0);
    CHECK(select_terrain_lod(100.0F, 100.0F) == 1);
    CHECK(select_terrain_lod(199.9F, 100.0F) == 1);
    CHECK(select_terrain_lod(200.0F, 100.0F) == 2);
    CHECK(select_terrain_lod(400.0F, 100.0F) == 3);
    CHECK(select_terrain_lod(1.0e9F, 100.0F) == kTerrainLodLevels - 1);

    const ChunkGrid grid = make_grid(2);
    // kTerrainLodBaseFactor times the 64 x 30 x 64 box's diagonal.
    STATIC_REQUIRE(kTerrainLodBaseFactor > 2.0F);
    CHECK(terrain_lod_base_distance(grid.chunks) ==
          Approx(kTerrainLodBaseFactor * std::sqrt((64.0F * 64.0F * 2.0F) + (30.0F * 30.0F))));
    CHECK(terrain_lod_base_distance({}) == 1.0F);
}

TEST_CASE("the morph range lies inside its level's range and packs as two half floats",
          "[terrain][render]") {
    for (std::uint32_t lod = 0; lod < kTerrainLodLevels; ++lod) {
        const TerrainMorphRange range = terrain_morph_range(lod, 100.0F);
        const float level_range = 100.0F * static_cast<float>(1U << lod);
        CHECK(range.start == Approx(kTerrainMorphStart * level_range));
        CHECK(range.end == Approx(kTerrainMorphEnd * level_range));
        const glm::vec2 unpacked = glm::unpackHalf2x16(pack_terrain_morph_range(range));
        CHECK(unpacked.x == Approx(range.start).epsilon(1.0e-3));
        CHECK(unpacked.y == Approx(range.end).epsilon(1.0e-3));
    }
    // Ranges past the largest half stay finite.
    const glm::vec2 huge = glm::unpackHalf2x16(pack_terrain_morph_range({1.0e6F, 2.0e6F}));
    CHECK(std::isfinite(huge.x));
    CHECK(std::isfinite(huge.y));
    CHECK(huge.y == 65504.0F);
}

TEST_CASE("distance_to_box is zero inside and Euclidean outside", "[terrain][render]") {
    const core::Vec3 lo{0.0F, 0.0F, 0.0F};
    const core::Vec3 hi{2.0F, 2.0F, 2.0F};
    CHECK(distance_to_box({1.0F, 1.0F, 1.0F}, lo, hi) == 0.0F);
    CHECK(distance_to_box({5.0F, 1.0F, 1.0F}, lo, hi) == Approx(3.0F));
    CHECK(distance_to_box({5.0F, 6.0F, 1.0F}, lo, hi) == Approx(5.0F));
}

TEST_CASE("box culling rejects a box behind the camera and keeps depth-clipped casters",
          "[terrain][render]") {
    const core::Camera camera = camera_at({0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F});
    const core::Mat4 vp = camera.view_projection();
    const core::Vec3 ahead_min{-1.0F, -1.0F, -11.0F};
    const core::Vec3 ahead_max{1.0F, 1.0F, -9.0F};
    CHECK_FALSE(box_outside_view(vp, ahead_min, ahead_max, true));
    // Behind the camera: outside the near plane only, so a cascade (no depth planes) keeps it.
    const core::Vec3 behind_min{-1.0F, -1.0F, 9.0F};
    const core::Vec3 behind_max{1.0F, 1.0F, 11.0F};
    CHECK(box_outside_view(vp, behind_min, behind_max, true));
    // Far to the side: outside an x plane, culled with or without depth planes.
    const core::Vec3 side_min{500.0F, -1.0F, -11.0F};
    const core::Vec3 side_max{502.0F, 1.0F, -9.0F};
    CHECK(box_outside_view(vp, side_min, side_max, true));
    CHECK(box_outside_view(vp, side_min, side_max, false));

    // An orthographic cascade of the unit cube: in front of its near plane, still a caster.
    const core::Mat4 identity{1.0F};
    CHECK_FALSE(box_outside_view(identity, {-0.5F, -0.5F, -5.0F}, {0.5F, 0.5F, -4.0F}, false));
    CHECK(box_outside_view(identity, {-0.5F, -0.5F, -5.0F}, {0.5F, 0.5F, -4.0F}, true));
}

TEST_CASE("neighbouring chunks are at most one level apart and meet without cracks",
          "[terrain][render]") {
    const ChunkGrid grid = make_grid(16);
    const float base = terrain_lod_base_distance(grid.chunks);
    const auto chunk_at = [&](std::uint32_t x, std::uint32_t z) -> const TerrainChunk& {
        return grid.chunks[(static_cast<std::size_t>(z) * grid.side) + x];
    };

    std::uint32_t pairs_checked = 0;
    std::uint32_t level_changes = 0;
    // Cameras over and around the terrain, low and high.
    for (int cx = -9; cx <= 9; ++cx) {
        for (int cz = -9; cz <= 9; ++cz) {
            for (const float height : {2.0F, 40.0F, 300.0F}) {
                const core::Vec3 eye{static_cast<float>(cx) * 61.0F, height,
                                     static_cast<float>(cz) * 59.0F};
                const auto lod_of = [&](const TerrainChunk& chunk) {
                    return select_terrain_lod(
                        distance_to_box(eye, chunk.bounds_min, chunk.bounds_max), base);
                };
                for (std::uint32_t z = 0; z < grid.side; ++z) {
                    for (std::uint32_t x = 0; x < grid.side; ++x) {
                        const TerrainChunk& a = chunk_at(x, z);
                        for (const bool along_x : {true, false}) {
                            if ((along_x && x + 1 == grid.side) ||
                                (!along_x && z + 1 == grid.side)) {
                                continue;
                            }
                            const TerrainChunk& b =
                                along_x ? chunk_at(x + 1, z) : chunk_at(x, z + 1);
                            const std::uint32_t la = lod_of(a);
                            const std::uint32_t lb = lod_of(b);
                            const std::uint32_t fine = std::min(la, lb);
                            const std::uint32_t coarse = std::max(la, lb);
                            REQUIRE(coarse - fine <= 1);
                            ++pairs_checked;
                            if (fine == coarse) {
                                continue;
                            }
                            ++level_changes;
                            // Points of the shared edge, at the bottom, middle and top of the
                            // chunks' heights: the finer chunk's edge has finished its morph (it
                            // lies on the coarser level) and the coarser chunk's has not begun its
                            // own morph toward the level beyond.
                            // The ranges as the vertex stage reads them: half floats.
                            const TerrainMorphRange fine_range =
                                as_shader_reads(terrain_morph_range(fine, base));
                            const TerrainMorphRange coarse_range =
                                as_shader_reads(terrain_morph_range(coarse, base));
                            for (int step = 0; step <= 8; ++step) {
                                const float t = static_cast<float>(step) / 8.0F;
                                for (const float y : {0.0F, 15.0F, 30.0F}) {
                                    const core::Vec3 point =
                                        along_x ? core::Vec3{a.bounds_max.x, y,
                                                             a.bounds_min.z + (t * kChunkMeters)}
                                                : core::Vec3{a.bounds_min.x + (t * kChunkMeters), y,
                                                             a.bounds_max.z};
                                    const float d = glm::length(point - eye);
                                    CHECK(morph_factor(d, fine_range) == 1.0F);
                                    if (coarse + 1 < kTerrainLodLevels) {
                                        CHECK(morph_factor(d, coarse_range) == 0.0F);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    CHECK(pairs_checked > 0);
    CHECK(level_changes > 100);
}

TEST_CASE("plan_terrain gives every chunk an instance and culls per view and per cascade",
          "[terrain][render]") {
    const ChunkGrid grid = make_grid(4);
    TerrainInput input = make_input(grid);
    input.translation = {1000.0F, 5.0F, -20.0F};
    // A camera in the terrain's middle looking along -Z sees about half of it.
    const core::Camera camera = camera_at(input.translation + core::Vec3{0.0F, 50.0F, 0.0F},
                                          input.translation + core::Vec3{0.0F, 0.0F, -100.0F});

    // One cascade holding everything (a large orthographic box) and one holding nothing.
    std::array<shadows::ShadowCascadeData, shadows::kCascadeCount> cascades{};
    const core::Mat4 everything =
        glm::ortho(-5000.0F, 5000.0F, -5000.0F, 5000.0F, -5000.0F, 5000.0F);
    const core::Mat4 nothing = glm::translate(core::Mat4{1.0F}, core::Vec3{100.0F, 100.0F, 0.0F});
    for (std::size_t i = 0; i < cascades.size(); ++i) {
        const core::Mat4& matrix = i == 0 ? everything : nothing;
        std::copy_n(glm::value_ptr(matrix), 16, cascades[i].view_projection);
    }

    const TerrainPlan plan = plan_terrain(input, camera, cascades, 12);
    REQUIRE(plan.instances.size() == grid.chunks.size());
    CHECK(plan.view.size() + plan.culled == grid.chunks.size());
    CHECK(plan.culled > 0);
    CHECK_FALSE(plan.view.empty());
    CHECK(plan.cascades[0].size() == grid.chunks.size());
    for (std::size_t i = 1; i < plan.cascades.size(); ++i) {
        CHECK(plan.cascades[i].empty());
    }

    const float base = terrain_lod_base_distance(grid.chunks);
    for (const TerrainChunkDraw& draw : plan.view) {
        const TerrainChunk& chunk = grid.chunks[draw.chunk];
        CHECK(draw.instance == 12 + draw.chunk);
        CHECK(draw.lod == select_terrain_lod(distance_to_box(camera.position,
                                                             chunk.bounds_min + input.translation,
                                                             chunk.bounds_max + input.translation),
                                             base));
        const InstanceData& instance = plan.instances[draw.chunk];
        CHECK(instance.reserved == pack_terrain_morph_range(terrain_morph_range(draw.lod, base)));
        CHECK(instance.model[12] == input.translation.x);
        CHECK(instance.model[13] == input.translation.y);
        CHECK(instance.model[14] == input.translation.z);
        CHECK(instance.model[0] == 1.0F);
        CHECK(instance.entity_index == 7);
        CHECK(instance.entity_generation == 3);
        CHECK(instance.flags == 5);
    }

    // A terrain that casts no shadow is in no cascade; an incomplete one plans nothing.
    input.casts_shadow = false;
    const TerrainPlan unshadowed = plan_terrain(input, camera, cascades, 0);
    for (const auto& cascade : unshadowed.cascades) {
        CHECK(cascade.empty());
    }
    input.index_counts[2] = 0;
    CHECK_FALSE(is_drawable(input));
    const TerrainPlan empty = plan_terrain(input, camera, cascades, 0);
    CHECK(empty.instances.empty());
    CHECK(empty.view.empty());
}

namespace {

// Records the draws of a pass: 'm' an indexed draw, 'b' a non-indexed one.
class TerrainRecorder final : public rhi::CommandList {
public:
    std::string order;
    std::vector<rhi::PipelineHandle> pipelines;
    std::vector<std::uint32_t> first_instances;

    void transition_swapchain_image(rhi::SwapchainImageBarrier) override {}
    void begin_rendering(const float*, rhi::ImageHandle, float) override {}
    void end_rendering() override {}
    void begin_shadow_rendering(rhi::ImageHandle, std::uint32_t, std::uint32_t, float) override {}
    void begin_offscreen_rendering(const rhi::OffscreenRenderingDesc&) override {}
    void bind_pipeline(rhi::PipelineHandle pipeline) override {
        pipelines.push_back(pipeline);
    }
    void bind_vertex_buffer(rhi::BufferHandle) override {}
    void bind_vertex_buffers(std::uint32_t, std::span<const rhi::BufferHandle>,
                             std::span<const std::uint64_t>) override {}
    void bind_index_buffer(rhi::BufferHandle) override {}
    void draw(std::uint32_t) override {
        order.push_back('b');
    }
    void draw_indexed(std::uint32_t, std::uint32_t, std::uint32_t,
                      std::uint32_t first_instance) override {
        order.push_back('m');
        first_instances.push_back(first_instance);
    }
    void draw_indexed_indirect(rhi::BufferHandle, std::uint64_t, std::uint32_t,
                               std::uint32_t) override {
        order.push_back('v');
    }
    void push_constants(rhi::PipelineHandle, const void*, std::uint32_t) override {}
    void transition_image(rhi::ImageHandle, rhi::ResourceState, rhi::ResourceState) override {}
    void transition_image(rhi::ImageHandle, const rhi::ImageSubresourceRange&, rhi::ResourceState,
                          rhi::ResourceState) override {}
    void dispatch(std::uint32_t, std::uint32_t, std::uint32_t) override {}
    void bind_compute_resources(rhi::PipelineHandle, const rhi::ComputeJobDesc&) override {}
    void bind_pass_inputs(rhi::PipelineHandle, const rhi::PassInputs&) override {}
    void memory_barrier(rhi::ResourceState, rhi::ResourceState) override {}
};

lighting::LightData sun() {
    lighting::LightData light;
    light.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    light.position_or_direction[1] = -1.0F;
    light.intensity = 3.0F;
    return light;
}

FrameInput terrain_frame(std::span<const lighting::LightData> lights, const TerrainInput* terrain) {
    FrameInput input;
    input.render_width = 128;
    input.render_height = 128;
    input.camera = camera_at({0.0F, 60.0F, 0.0F}, {0.0F, 0.0F, -100.0F});
    input.lights = lights;
    input.terrain = terrain;
    return input;
}

} // namespace

TEST_CASE("the scene renderer draws the terrain's visible chunks after the meshes and in every "
          "cascade",
          "[terrain][render][scene_renderer]") {
    test::CountingDevice device;
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    SceneRenderer renderer(device, desc);
    const lighting::LightData lights[] = {sun()};
    const ChunkGrid grid = make_grid(4);
    const TerrainInput terrain = make_input(grid);

    // Without a terrain nothing about it is drawn or counted.
    renderer.begin_frame(terrain_frame(lights, nullptr));
    const FrameStats plain = renderer.frame_stats();
    CHECK(plain.terrain_chunks_drawn == 0);
    CHECK(plain.terrain_chunks_culled == 0);
    CHECK(plain.terrain_shadow_chunks == 0);
    TerrainRecorder plain_cmd;
    renderer.record_scene(plain_cmd, {});
    const auto plain_meshes = std::count(plain_cmd.order.begin(), plain_cmd.order.end(), 'm');
    CHECK(plain_meshes == 0);
    CHECK(device.terrain_uploads() == 0);

    renderer.begin_frame(terrain_frame(lights, &terrain));
    const FrameStats stats = renderer.frame_stats();
    // The terrain's layer record (0037:T002a) is uploaded with the frame that draws it.
    REQUIRE(device.terrain_uploads() == 1);
    const TerrainParams expected = make_terrain_params(terrain.material);
    REQUIRE(device.terrain_bytes().size() == sizeof(TerrainParams));
    const auto expected_bytes = std::as_bytes(std::span(&expected, 1));
    CHECK(std::equal(
        expected_bytes.begin(), expected_bytes.end(), device.terrain_bytes().begin(),
        [](std::byte a, std::uint8_t b) { return std::to_integer<std::uint8_t>(a) == b; }));
    REQUIRE(stats.shadows_active);
    CHECK(stats.terrain_chunks_drawn > 0);
    CHECK(stats.terrain_chunks_drawn + stats.terrain_chunks_culled == grid.chunks.size());
    CHECK(stats.draws_submitted == plain.draws_submitted);

    TerrainRecorder scene_cmd;
    renderer.record_scene(scene_cmd, {});
    CHECK(std::count(scene_cmd.order.begin(), scene_cmd.order.end(), 'm') ==
          stats.terrain_chunks_drawn);
    for (const std::uint32_t first : scene_cmd.first_instances) {
        CHECK(first < grid.chunks.size());
    }

    std::uint32_t shadow_draws = 0;
    for (std::uint32_t cascade = 0; cascade < shadows::kCascadeCount; ++cascade) {
        TerrainRecorder shadow_cmd;
        renderer.record_shadow_cascade(shadow_cmd, cascade);
        shadow_draws += static_cast<std::uint32_t>(
            std::count(shadow_cmd.order.begin(), shadow_cmd.order.end(), 'm'));
    }
    CHECK(shadow_draws == stats.terrain_shadow_chunks);
    CHECK(shadow_draws > 0);

    // Without shadows the terrain casts into no cascade.
    FrameInput unshadowed = terrain_frame(lights, &terrain);
    unshadowed.shadows_enabled = false;
    renderer.begin_frame(unshadowed);
    CHECK(renderer.frame_stats().terrain_shadow_chunks == 0);
    CHECK(renderer.frame_stats().terrain_chunks_drawn == stats.terrain_chunks_drawn);

    // An incomplete terrain is not drawn.
    TerrainInput broken = terrain;
    broken.index_buffers[1] = {};
    renderer.begin_frame(terrain_frame(lights, &broken));
    CHECK(renderer.frame_stats().terrain_chunks_drawn == 0);
}

TEST_CASE("the terrain layer record carries the layers, the weight map and the shading constants",
          "[terrain][render]") {
    STATIC_REQUIRE(kTerrainMaterialLayers == 4);
    STATIC_REQUIRE(sizeof(TerrainParams) == rhi::kTerrainParamsSize);
    STATIC_REQUIRE(kTerrainTriplanarFull < kTerrainTriplanarBegin);
    STATIC_REQUIRE(kTerrainFarBlendStart < kTerrainFarBlendEnd);

    // Defaults: no textures, the default tiling and contrast, no triplanar layer.
    const TerrainParams defaults = make_terrain_params(TerrainMaterial{});
    for (std::size_t i = 0; i < kTerrainMaterialLayers; ++i) {
        CHECK(defaults.base_color_textures[i] == kNoTexture);
        CHECK(defaults.normal_textures[i] == kNoTexture);
        CHECK(defaults.roughness_textures[i] == kNoTexture);
        CHECK(defaults.height_textures[i] == kNoTexture);
        CHECK(defaults.tiling[i] == 4.0F);
        CHECK(defaults.blend_contrast[i] == 0.5F);
        CHECK(defaults.triplanar[i] == 0U);
        CHECK(defaults.fallback_colors[i] == kTerrainFallbackColors[i]);
    }
    CHECK(defaults.weight_texture == kNoTexture);
    CHECK(defaults.sample_count == 0U);
    CHECK(defaults.flags == kTerrainFlagHasTerrain);
    CHECK(defaults.macro_scale == kTerrainMacroScale);
    CHECK(defaults.macro_strength == kTerrainMacroStrength);
    CHECK(defaults.far_tiling_scale == kTerrainFarTilingScale);
    CHECK(defaults.far_blend_start == kTerrainFarBlendStart);
    CHECK(defaults.far_blend_end == kTerrainFarBlendEnd);
    CHECK(defaults.triplanar_begin == kTerrainTriplanarBegin);
    CHECK(defaults.triplanar_full == kTerrainTriplanarFull);
    CHECK(defaults.height_blend_depth == kTerrainHeightBlendDepth);

    // Indices pass through; tilings and contrasts are clamped, non-finite values replaced.
    TerrainMaterial material;
    material.weight_texture = 7;
    material.sample_count = 513;
    material.layers[0] = TerrainLayerInput{.base_color_texture = 1,
                                           .normal_texture = 2,
                                           .roughness_texture = 3,
                                           .height_texture = 4,
                                           .tiling_meters = 0.0F,
                                           .blend_contrast = -1.0F};
    material.layers[1].tiling_meters = std::nanf("");
    material.layers[1].blend_contrast = 3.0F;
    material.layers[2].triplanar = true;
    material.layers[2].tiling_meters = 12.0F;
    material.layers[3].blend_contrast = std::nanf("");
    const TerrainParams params = make_terrain_params(material);
    CHECK(params.base_color_textures[0] == 1U);
    CHECK(params.normal_textures[0] == 2U);
    CHECK(params.roughness_textures[0] == 3U);
    CHECK(params.height_textures[0] == 4U);
    CHECK(params.tiling[0] == kTerrainMinTiling);
    CHECK(params.blend_contrast[0] == 0.0F);
    CHECK(params.tiling[1] == 4.0F);
    CHECK(params.blend_contrast[1] == 1.0F);
    CHECK(params.triplanar[2] == 1U);
    CHECK(params.tiling[2] == 12.0F);
    CHECK(params.blend_contrast[3] == 0.0F);
    CHECK(params.weight_texture == 7U);
    CHECK(params.sample_count == 513U);
}
