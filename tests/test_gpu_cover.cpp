// The map from above on a real GPU: the heights that shaders/cover.slang reads from it (0053:T003),
// and what the rain does to the ground around a roof (0053:T005).
// Hidden (gpu_bench.hpp); run it with `aurore_gpu_tests "[gpu]"`.

#include <aurore/core/light_units.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/vec4.hpp>
#include <span>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using rhi::BufferRange;

namespace {

constexpr std::uint32_t kSize = 64;

float ground(float x, float z) {
    return (0.1F * x) + (0.05F * z);
}

// The middle of a texel near a place, which a step of the map never moves.
float middle(float value) {
    return (std::floor(value * 16.0F) + 0.5F) / 16.0F;
}

} // namespace

TEST_CASE("the map from above gives the height of the ground, roofs and crowns",
          "[.][gpu][scene_renderer][cover]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        std::vector<rhi::BufferHandle> buffers;
        const auto keep = [&](std::span<const std::byte> bytes, rhi::BufferUsage usage) {
            return buffers.emplace_back(bench.buffer(bytes, usage));
        };
        // A level square of one metre each way, and the terrain's slope.
        const std::array<float, 12> square{-1, 0, -1, 1, 0, -1, -1, 0, 1, 1, 0, 1};
        const std::array<float, 36> attributes{};
        std::array<float, 16> slope{};
        for (std::size_t i = 0; i < 4; ++i) {
            const float x = square.at(i * 3) * 100.0F;
            const float z = square.at((i * 3) + 2) * 100.0F;
            slope.at(i * 4) = x;
            slope.at((i * 4) + 1) = slope.at((i * 4) + 3) = ground(x, z);
            slope.at((i * 4) + 2) = z;
        }
        const auto vertex = rhi::BufferUsage::VertexBuffer;
        const rhi::BufferHandle positions = keep(std::as_bytes(std::span(square)), vertex);
        const rhi::BufferHandle shading = keep(std::as_bytes(std::span(attributes)), vertex);
        const rhi::BufferHandle hill = keep(std::as_bytes(std::span(slope)), vertex);
        const rhi::BufferHandle indices =
            keep(std::as_bytes(std::span(test::kQuadIndices)), rhi::BufferUsage::IndexBuffer);
        const std::array<std::byte, 4> white{std::byte{255}, std::byte{255}, std::byte{255},
                                             std::byte{255}};
        const rhi::Texture texture = device.create_texture({.width = 1, .height = 1}, white);

        const auto slab = [&](const core::Vec3& place, bool casts_shadow) {
            Draw draw;
            draw.position_buffer = positions;
            draw.attribute_buffer = shading;
            draw.index_buffer = indices;
            draw.index_count = 6;
            draw.bindless_texture_index = texture.bindless_index;
            draw.casts_shadow = casts_shadow;
            draw.model = glm::translate(core::Mat4{1.0F}, place);
            return draw;
        };
        // Two roofs, one over the other, and a marker of the editor.
        const std::array draws{slab({8.0F, 5.0F, 0.0F}, true), slab({8.0F, 3.0F, 0.0F}, true),
                               slab({0.0F, 9.0F, 8.0F}, false)};
        const std::array<TerrainChunk, 1> chunks{
            {{.lods = {{{hill, shading}, {hill, shading}, {hill, shading}, {hill, shading}}},
              .bounds_min = {-100.0F, -15.0F, -100.0F},
              .bounds_max = {100.0F, 15.0F, 100.0F}}}};
        TerrainInput terrain;
        terrain.chunks = chunks;
        terrain.index_buffers.fill(indices);
        terrain.index_counts.fill(6);
        // A crown 6 m over its foot. It bends in the wind, casts no shadow and is too far away for
        // the view.
        const std::array<VegetationTypeInput, 1> types{{{.draw_distance = 5.0F,
                                                         .cast_shadows = false,
                                                         .radius = 4.0F,
                                                         .stiffness = 0.0F,
                                                         .draw_count = 1}}};
        const std::array<VegetationDrawInput, 1> parts{
            {{.position_buffer = positions,
              .attribute_buffer = shading,
              .index_buffer = indices,
              .index_count = 6,
              .part_transform = glm::translate(core::Mat4{1.0F}, core::Vec3{0.0F, 3.0F, 0.0F}),
              .bindless_texture_index = texture.bindless_index,
              .radius = 4.0F}}};
        const std::array<VegetationInstance, 1> plants{
            {{.position = {-14.0F, 1.0F, 12.0F}, .scale = 2.0F}}};
        const VegetationInput vegetation{.types = types,
                                         .draws = parts,
                                         .instances = plants,
                                         .revision = 1,
                                         .wind_velocity = {15.0F, 0.0F, 0.0F}};
        const std::array<gpu_layouts::MaterialParams, 1> materials{};
        std::array<lighting::LightData, 1> lights{};
        lights[0].type = static_cast<std::uint32_t>(lighting::LightType::Directional);
        lights[0].position_or_direction[1] = -1.0F;
        lights[0].intensity = 3.0F;
        const ParticleInput rain{.rain = 1.0F};

        std::vector<glm::vec4> places; // x, z, the height
        const auto expect = [&places](float x, float z, float height) {
            places.emplace_back(middle(x), middle(z), height, 0.0F);
        };
        for (int i = 0; i < 40; ++i) {
            const float x = middle(static_cast<float>(i * 7 % 43) - 24.0F);
            const float z = middle(static_cast<float>(i * 11 % 41) - 26.0F);
            const bool covered = (std::abs(x - 8.0F) < 2.0F && std::abs(z) < 2.0F) ||
                                 (std::abs(x + 14.0F) < 3.0F && std::abs(z - 12.0F) < 3.0F);
            if (!covered) {
                expect(x, z, ground(x, z));
            }
        }
        for (const float side : {-0.9F, 0.0F, 0.9F}) {
            expect(8.0F + side, -side, 5.0F);
            expect(-14.0F + (2.0F * side), 12.0F + side, 7.0F);
        }
        expect(0.0F, 8.0F, ground(middle(0.0F), middle(8.0F))); // under the marker
        const rhi::PipelineHandle read =
            bench.compute_pipeline("#include \"" AURORE_SHADERS_DIR "/cover.slang\"\n"
                                   R"(
struct PassResources {
    StructuredBuffer<CoverParams> params;
    Texture2D<float> cover_map;
    StructuredBuffer<float4> places;
    RWStructuredBuffer<uint> heights;
    RWStructuredBuffer<uint> wrong;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(1, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const float4 place = pass.places[id.x];
    const float height = cover_height(pass.params[0], pass.cover_map, place.xy);
    pass.heights[id.x] = asuint(height);
    pass.wrong[id.x] = abs(height - place.z) < 0.002 ? 0 : 1 + uint(abs(height - place.z) * 1000.0);
}
)");
        const rhi::PipelineHandle compare = bench.compute_pipeline(R"(
struct PassResources {
    StructuredBuffer<float> before;
    StructuredBuffer<float> after;
    RWStructuredBuffer<uint> wrong;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(1, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    pass.wrong[id.x] = abs(pass.before[id.x] - pass.after[id.x]) < 0.0002 ? 0 : 1;
}
)");
        const std::size_t bytes = places.size() * sizeof(std::uint32_t);
        const rhi::BufferHandle expected = keep(std::as_bytes(std::span(places)), {});
        const std::vector<std::uint32_t> none(places.size(), 0);

        SceneRendererDesc desc;
        desc.color_format = rhi::Format::R8G8B8A8_SRGB;
        const rhi::ImageHandle color = bench.target(kSize);
        {
            SceneRenderer renderer(device, desc);
            render_graph::TransientPool pool(device);
            FrameInput input;
            input.camera.aspect = 1.0F;
            input.render_width = input.render_height = kSize;
            input.lights = lights;
            input.draws = draws;
            input.materials = materials;
            input.terrain = &terrain;
            input.vegetation = &vegetation;
            input.particles = &rain;
            input.time_seconds = 1.0;

            std::vector<rhi::BufferHandle> heights;
            // The second place is no whole number of steps away from the first.
            for (const core::Vec3 camera :
                 {core::Vec3{0.0F, 3.0F, 0.0F}, core::Vec3{5.3F, 4.0F, -4.7F}}) {
                input.camera.position = camera;
                input.camera.target = camera + core::Vec3{1.0F, 0.0F, 0.0F};
                input.time_seconds += 1.7;
                renderer.begin_frame(input);
                REQUIRE(renderer.frame_stats().cover_drawn);
                REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
                    pool.begin_frame();
                    render_graph::RenderGraph graph(pool);
                    renderer.add_passes(
                        graph,
                        {.color = graph.import_image(
                             "output", {.image = color,
                                        .initial_state = rhi::ResourceState::Undefined,
                                        .final_state = rhi::ResourceState::ShaderReadOnly})});
                    graph.compile();
                    graph.execute(cmd);
                }));
                const CoverMap map = renderer.cover_map();
                REQUIRE(map.image.valid());
                const rhi::BufferHandle params = keep(std::as_bytes(std::span(&map.params, 1)), {});
                const rhi::BufferHandle found = buffers.emplace_back(bench.buffer(bytes));
                const rhi::BufferHandle wrong = buffers.emplace_back(bench.buffer(bytes));
                REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
                    cmd.bind_pipeline(read);
                    cmd.bind_group(read, "pass",
                                   {{"params", BufferRange{.buffer = params}},
                                    {"cover_map", rhi::SampledTextureView{.image = map.image}},
                                    {"places", BufferRange{.buffer = expected}},
                                    {"heights", BufferRange{.buffer = found}},
                                    {"wrong", BufferRange{.buffer = wrong}}});
                    cmd.dispatch(static_cast<std::uint32_t>(places.size()), 1, 1);
                }));
                CHECK(bench.difference(wrong, none) == "none");
                heights.push_back(found);
            }
            // The map moved, and every place kept its height but for the rounding of the depth. A
            // shift by one texel would change the slope's by 3 mm or more.
            const rhi::BufferHandle wrong = buffers.emplace_back(bench.buffer(bytes));
            REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
                cmd.bind_pipeline(compare);
                cmd.bind_group(compare, "pass",
                               {{"before", BufferRange{.buffer = heights[0]}},
                                {"after", BufferRange{.buffer = heights[1]}},
                                {"wrong", BufferRange{.buffer = wrong}}});
                cmd.dispatch(static_cast<std::uint32_t>(places.size()), 1, 1);
            }));
            CHECK(bench.difference(wrong, none) == "none");
        }
        device.destroy_image(color);
        device.destroy_texture(texture);
        for (const rhi::BufferHandle buffer : buffers) {
            device.destroy_buffer(buffer);
        }
    }
    log.check_clean();
}

TEST_CASE("rain darkens open ground and leaves the ground under a roof as it was",
          "[.][gpu][scene_renderer][cover]") {
    const test::GpuLog log;
    {
        constexpr std::uint32_t kWide = 256;
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        const std::array<float, 12> square{-1, 0, -1, 1, 0, -1, -1, 0, 1, 1, 0, 1};
        std::array<float, 36> attributes{};
        for (std::size_t vertex = 0; vertex < 4; ++vertex) {
            attributes.at((vertex * 9) + 1) = 1.0F; // the normal
        }
        const rhi::BufferHandle positions =
            bench.buffer(std::as_bytes(std::span(square)), rhi::BufferUsage::VertexBuffer);
        const rhi::BufferHandle shading =
            bench.buffer(std::as_bytes(std::span(attributes)), rhi::BufferUsage::VertexBuffer);
        const rhi::BufferHandle indices = bench.buffer(std::as_bytes(std::span(test::kQuadIndices)),
                                                       rhi::BufferUsage::IndexBuffer);
        const std::array<std::byte, 4> white{std::byte{255}, std::byte{255}, std::byte{255},
                                             std::byte{255}};
        const rhi::Texture texture = device.create_texture({.width = 1, .height = 1}, white);
        const auto slab = [&](const core::Vec3& place, float half_side, std::uint32_t material) {
            Draw draw;
            draw.position_buffer = positions;
            draw.attribute_buffer = shading;
            draw.index_buffer = indices;
            draw.index_count = 6;
            draw.double_sided = true;
            draw.bindless_texture_index = texture.bindless_index;
            draw.material_index = material;
            draw.model = glm::scale(glm::translate(core::Mat4{1.0F}, place),
                                    core::Vec3{half_side, 1.0F, half_side});
            return draw;
        };
        // The ground, a roof of 8 m over it, and a plate of metal in the open.
        const std::array draws{slab({0.0F, 0.0F, 0.0F}, 30.0F, 0),
                               slab({0.0F, 6.0F, 0.0F}, 4.0F, 0),
                               slab({9.0F, 0.05F, 0.0F}, 1.0F, 1)};
        std::array<gpu_layouts::MaterialParams, 2> materials{};
        for (gpu_layouts::MaterialParams& material : materials) {
            std::ranges::fill(material.albedo, 0.5F);
            material.roughness = 1.0F;
            material.base_color_texture = material.normal_texture = material.roughness_texture =
                material.metallic_texture = material.occlusion_texture =
                    gpu_layouts::kInvalidBindlessIndex;
        }
        materials[1].metallic = 1.0F;
        const ParticleInput storm{.rain = 1.0F};
        const ParticleInput clear{};

        FrameInput input;
        input.camera.position = {2.0F, 5.0F, 16.0F};
        input.camera.target = {2.0F, 0.0F, 0.0F};
        input.camera.aspect = 1.0F;
        input.render_width = input.render_height = kWide;
        input.draws = draws;
        input.materials = materials;
        input.shadows_enabled = false;
        // The metal mirrors the sun into the camera.
        const core::Vec3 view =
            glm::normalize(core::Vec3{9.0F, 0.0F, 0.0F} - input.camera.position);
        std::array<lighting::LightData, 1> lights{};
        lights[0].type = static_cast<std::uint32_t>(lighting::LightType::Directional);
        // The way of the light is that of the view back, turned over by the level metal.
        lights[0].position_or_direction[0] = -view.x;
        lights[0].position_or_direction[1] = view.y;
        lights[0].position_or_direction[2] = -view.z;
        std::ranges::fill(lights[0].color, 1.0F);
        lights[0].intensity = 1.2F * core::kRelativeIntensityScale;
        input.lights = lights;

        const rhi::ImageHandle color = bench.target(kWide);
        const core::Mat4 matrix =
            core::perspective(input.camera.fov_radians, input.camera.aspect,
                              input.camera.near_plane, input.camera.far_plane) *
            input.camera.view();
        using Image = std::vector<std::uint8_t>;
        const auto red = [&](const Image& image, float x) {
            const glm::vec4 clip = matrix * glm::vec4(x, 0.0F, 0.0F, 1.0F);
            const auto pixel = [&](float ndc) {
                REQUIRE(std::abs(ndc) < 1.0F);
                return static_cast<std::size_t>((ndc * 0.5F + 0.5F) * static_cast<float>(kWide));
            };
            return static_cast<int>(
                image.at(((pixel(clip.y / clip.w) * kWide) + pixel(clip.x / clip.w)) * 4));
        };
        {
            SceneRendererDesc desc;
            desc.color_format = rhi::Format::R8G8B8A8_SRGB;
            SceneRenderer renderer(device, desc);
            render_graph::TransientPool pool(device);
            const auto image_at = [&](double seconds, const ParticleInput& particles) {
                input.time_seconds = seconds;
                input.particles = &particles;
                renderer.begin_frame(input);
                REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
                    pool.begin_frame();
                    render_graph::RenderGraph graph(pool);
                    renderer.add_passes(
                        graph,
                        {.color = graph.import_image(
                             "output", {.image = color,
                                        .initial_state = rhi::ResourceState::Undefined,
                                        .final_state = rhi::ResourceState::ShaderReadOnly})});
                    graph.compile();
                    graph.execute(cmd);
                }));
                return device.read_image_rgba8_sync(color, 0, 0, kWide, kWide).value_or(Image{});
            };
            const Image dry = image_at(0.0, clear);
            static_cast<void>(image_at(20.0, storm)); // with drops in the picture
            const Image wet = image_at(20.02, clear);
            const Image dried = image_at(200.0, clear);
            REQUIRE(dry.size() == std::size_t{kWide} * kWide * 4);

            // The metal and the ground beside it mirror the sun.
            CHECK(red(wet, 9.0F) > red(dry, 9.0F));
            CHECK(red(wet, 7.6F) > red(dry, 7.6F));
            // Away from there the ground gets darker, over a soft border at the roof's edge.
            const int darkest = red(dry, -6.0F) - red(wet, -6.0F);
            CHECK(darkest > 20);
            int between = 0;
            for (int step = 50; step < 300; ++step) {
                const float x = static_cast<float>(step) * 0.02F;
                const int darker = red(dry, -x) - red(wet, -x);
                if (x < 3.6F) {
                    CHECK(darker == 0);
                } else if (x < 4.4F) {
                    between += darker > 2 && darker < darkest - 2 ? 1 : 0;
                } else {
                    CHECK(darker > 20);
                }
            }
            CHECK(between >= 5);
            const bool as_before = dried == dry; // Catch2 cannot print whole images
            CHECK(as_before);
        }
        device.destroy_image(color);
        device.destroy_texture(texture);
        for (const rhi::BufferHandle buffer : {positions, shading, indices}) {
            device.destroy_buffer(buffer);
        }
    }
    log.check_clean();
}
