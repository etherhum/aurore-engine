// The movement of the particles on a real GPU against its C++ twin (0053:T002), and the rain and
// snow that a roof stops (0053:T004, T006). Hidden (gpu_bench.hpp); run it with `aurore_gpu_tests
// "[gpu]"`.

#include <aurore/core/camera.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/particle_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <span>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using rhi::BufferRange;

TEST_CASE("the GPU moves the particles like the C++ twin", "[.][gpu][scene_renderer][particles]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        constexpr std::uint32_t kCount = 2048;

        core::Camera camera;
        camera.position = {31.0F, 2.0F, -17.0F};
        camera.target = {30.0F, 1.0F, -30.0F};
        const ParticleParams params =
            make_particle_params({.dust = 1.0F,
                                  .pollen = 1.0F,
                                  .wind_velocity = {4.0F, 0.0F, 2.0F},
                                  .wind_gustiness = 0.5F},
                                 {}, camera, 1280, 720, 50.0F, 12.3, 0.05);
        const ParticleKind& kind = params.kinds[gpu_layouts::kParticlePollen];
        // The places before and after a step of the twin, and how far the GPU's are from the latter
        // in 1/10 mm: a rounding may bring a particle to the other side of the box.
        std::vector<glm::vec4> places;
        for (std::uint32_t slot = 0; slot < kCount; ++slot) {
            const core::Vec3 start = particle_start(kind, slot);
            places.emplace_back(start, 0.0F);
            places.emplace_back(particle_move(params, kind, start), 0.0F);
        }
        const rhi::PipelineHandle pipeline =
            bench.compute_pipeline("#include \"" AURORE_SHADERS_DIR "/particle_motion.slang\"\n"
                                   R"(
struct PassResources {
    StructuredBuffer<ParticleParams> params;
    StructuredBuffer<float4> places;
    RWStructuredBuffer<uint> far;
};
ParameterBlock<PassResources> pass;
[shader("compute")][numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    const ParticleParams params = pass.params[0];
    const ParticleKind kind = params.kinds[kParticlePollen];
    const float3 moved = particle_move(kind, pass.places[id.x * 2].xyz, params.drift,
                                       params.camera_position, params.time, params.time_step);
    const float3 apart = particle_wrap(moved - pass.places[id.x * 2 + 1].xyz, float3(0.0, 0.0, 0.0),
                                       kind.box_size);
    pass.far[id.x] = uint(length(apart) * 10000.0);
}
)");
        const rhi::BufferHandle record = bench.buffer(std::as_bytes(std::span(&params, 1)));
        const rhi::BufferHandle input = bench.buffer(std::as_bytes(std::span(places)));
        const rhi::BufferHandle far = bench.buffer(std::size_t{kCount} * 4);
        REQUIRE(device.run_compute_job([&](rhi::CommandList& cmd) {
            cmd.bind_pipeline(pipeline);
            cmd.bind_group(pipeline, "pass",
                           {{"params", BufferRange{.buffer = record}},
                            {"places", BufferRange{.buffer = input}},
                            {"far", BufferRange{.buffer = far}}});
            cmd.dispatch(kCount / 64, 1, 1);
        }));
        CHECK(bench.difference(far, std::vector<std::uint32_t>(kCount, 0U)) == "none");
        for (const rhi::BufferHandle buffer : {record, input, far}) {
            device.destroy_buffer(buffer);
        }
    }
    log.check_clean();
}

TEST_CASE("no rain or snow falls under a roof, also after a fast turn",
          "[.][gpu][scene_renderer][particles]") {
    const test::GpuLog log;
    {
        constexpr std::uint32_t kSize = 256;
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
        const auto slab = [&](float height, float half_side) {
            Draw draw;
            draw.position_buffer = positions;
            draw.attribute_buffer = shading;
            draw.index_buffer = indices;
            draw.index_count = 6;
            draw.double_sided = true;
            draw.bindless_texture_index = texture.bindless_index;
            draw.model =
                glm::scale(glm::translate(core::Mat4{1.0F}, core::Vec3{0.0F, height, 0.0F}),
                           core::Vec3{half_side, 1.0F, half_side});
            return draw;
        };
        const std::array<Draw, 2> under_roof{slab(0.0F, 30.0F), slab(4.0F, 30.0F)};
        // Smooth metal looks the same wet and dry, so only what falls changes the image.
        std::array<gpu_layouts::MaterialParams, 1> materials{};
        materials[0].roughness = 0.0F;
        materials[0].metallic = 1.0F;
        const rhi::ImageHandle color = bench.target(kSize);
        {
            // Frames of a storm, the last one after a turn to the other side, and the pixels that
            // what falls changes in it.
            const auto changed_pixels = [&](ParticleInput storm, std::span<const Draw> draws) {
                storm.wind_velocity = {14.0F, 0.0F, 3.0F};
                storm.wind_gustiness = 0.8F;
                std::array<std::vector<std::uint8_t>, 2> images;
                for (const bool falling : {false, true}) {
                    SceneRendererDesc desc;
                    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
                    SceneRenderer renderer(device, desc);
                    render_graph::TransientPool pool(device);
                    FrameInput input;
                    input.camera.position = {0.0F, 1.7F, 0.0F};
                    input.camera.aspect = 1.0F;
                    input.render_width = input.render_height = kSize;
                    input.draws = draws;
                    input.materials = materials;
                    input.particles = falling ? &storm : nullptr;
                    for (int i = 0; i < 40; ++i) {
                        input.camera.target = {i < 39 ? -5.0F : 5.0F, 1.7F, 0.0F};
                        input.time_seconds = i / 60.0;
                        renderer.begin_frame(input);
                        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
                            pool.begin_frame();
                            render_graph::RenderGraph graph(pool);
                            renderer.add_passes(
                                graph, {.color = graph.import_image(
                                            "output",
                                            {.image = color,
                                             .initial_state = rhi::ResourceState::Undefined,
                                             .final_state = rhi::ResourceState::ShaderReadOnly})});
                            graph.compile();
                            graph.execute(cmd);
                        }));
                    }
                    images.at(falling ? 1 : 0) =
                        device.read_image_rgba8_sync(color, 0, 0, kSize, kSize).value_or({});
                }
                std::size_t changed = 0;
                for (std::size_t i = 0; i < images[0].size(); i += 4) {
                    changed += std::equal(&images[0][i], &images[0][i] + 4, &images[1][i]) ? 0 : 1;
                }
                return changed;
            };
            for (const ParticleInput& weather :
                 {ParticleInput{.rain = 1.0F}, ParticleInput{.snow = 1.0F}}) {
                CAPTURE(weather.rain, weather.snow);
                CHECK(changed_pixels(weather, under_roof) == 0);
                CHECK(changed_pixels(weather, std::span(under_roof).first(1)) > 500);
            }
        }
        device.destroy_image(color);
        device.destroy_texture(texture);
        for (const rhi::BufferHandle buffer : {positions, shading, indices}) {
            device.destroy_buffer(buffer);
        }
    }
    log.check_clean();
}
