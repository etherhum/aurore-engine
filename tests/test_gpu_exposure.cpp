// The exposure that adapts, on a real GPU (0055:T004): the same image whatever the light is, right
// in its first frames, and no step past the target after the light changed. Hidden (gpu_bench.hpp);
// run it with `aurore_gpu_tests "[gpu]"`.

#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <glm/gtc/matrix_transform.hpp>
#include <span>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;

TEST_CASE("the GPU adapts the exposure to the light", "[.][gpu][scene_renderer][exposure]") {
    const test::GpuLog log;
    {
        constexpr std::uint32_t kSize = 128;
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
        Draw floor;
        floor.position_buffer = positions;
        floor.attribute_buffer = shading;
        floor.index_buffer = indices;
        floor.index_count = 6;
        floor.double_sided = true;
        floor.bindless_texture_index = texture.bindless_index;
        floor.model = glm::scale(core::Mat4{1.0F}, core::Vec3{100.0F, 1.0F, 100.0F});
        std::array<gpu_layouts::MaterialParams, 1> materials{};
        materials[0].roughness = 1.0F;
        lighting::LightData sun{};
        sun.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
        sun.position_or_direction[1] = -1.0F;
        sun.color[0] = sun.color[1] = sun.color[2] = 1.0F;
        const rhi::ImageHandle color = bench.target(kSize);
        {
            // The level of the floor in every frame, under a sun of `lux` per frame.
            const auto levels = [&](std::span<const float> lux) {
                SceneRendererDesc desc;
                desc.color_format = rhi::Format::R8G8B8A8_SRGB;
                SceneRenderer renderer(device, desc);
                render_graph::TransientPool pool(device);
                FrameInput input;
                input.camera.position = {0.0F, 5.0F, 0.0F};
                input.camera.target = {1.0F, 0.0F, 0.0F};
                input.camera.aspect = 1.0F;
                input.render_width = input.render_height = kSize;
                input.draws = std::span(&floor, 1);
                input.materials = materials;
                input.lights = std::span(&sun, 1);
                input.shadows_enabled = false;
                input.adaptive_exposure = AdaptiveExposure{.max_ev100 = 20.0F};
                std::vector<int> result;
                for (const float intensity : lux) {
                    sun.intensity = intensity;
                    input.time_seconds += 1.0 / 60.0;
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
                    const auto pixels =
                        device.read_image_rgba8_sync(color, kSize / 2, kSize / 2, 1, 1);
                    REQUIRE(pixels.has_value());
                    result.push_back(pixels->at(1));
                }
                return result;
            };
            // Two stops apart, the same grey from the first frame on.
            const std::vector<int> bright = levels(std::vector<float>(8, 50000.0F));
            const std::vector<int> dim = levels(std::vector<float>(8, 200000.0F));
            CAPTURE(bright, dim);
            CHECK(bright.front() > 60);
            CHECK(bright.front() < 160);
            for (std::size_t frame = 0; frame < bright.size(); ++frame) {
                CHECK(std::abs(bright.at(frame) - bright.back()) <= 1);
                CHECK(std::abs(dim.at(frame) - bright.back()) <= 1);
            }
            // The light rises by two stops after ten frames: too bright at first, then evenly back.
            std::vector<float> rise(100, 50000.0F);
            std::fill(rise.begin() + 10, rise.end(), 200000.0F);
            const std::vector<int> adapted = levels(rise);
            CAPTURE(adapted);
            CHECK(adapted.at(10) > bright.back() + 40);
            for (std::size_t frame = 11; frame < adapted.size(); ++frame) {
                CHECK(adapted.at(frame) <= adapted.at(frame - 1));
                CHECK(adapted.at(frame) >= bright.back() - 1);
            }
            CHECK(std::abs(adapted.back() - bright.back()) <= 1);
            CHECK(levels(rise) == adapted); // two runs, the same pixels
        }
        device.destroy_image(color);
        device.destroy_texture(texture);
        for (const rhi::BufferHandle buffer : {positions, shading, indices}) {
            device.destroy_buffer(buffer);
        }
    }
    log.check_clean();
}
