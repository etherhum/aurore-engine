// The UI drawing primitives of ADR-0047 Decision 3 (0047:T011) on a real GPU: straight-alpha
// blending, dynamic scissors and the frame slot. Hidden (gpu_bench.hpp); run it with
// `aurore_gpu_tests "[gpu]"`.

#include <aurore/rhi/device.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <stdexcept>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using rhi::ScissorRect;
using test::ColorQuad;
using test::Rgba;
using test::srgb;

namespace {

constexpr std::uint32_t kSize = 16;
constexpr std::size_t kQuadsPerFrame = 8;

// The whole target in one colour.
ColorQuad full_quad(const std::array<float, 4>& color) {
    return test::color_quad(-1.0F, -1.0F, 1.0F, 1.0F, color);
}

constexpr std::array<float, 4> kBlue{0.0F, 0.0F, 1.0F, 1.0F};
constexpr std::array<float, 4> kHalfRed{1.0F, 0.0F, 0.0F, 0.5F};
constexpr std::array<float, 4> kGreen{0.0F, 1.0F, 0.0F, 1.0F};

} // namespace

TEST_CASE("UI draws blend, clip and reuse frame slots on the GPU", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        const std::uint32_t slots = device.frames_in_flight();
        REQUIRE(slots >= 1);

        const auto vertex = bench.compile(rhi::ShaderStage::Vertex, test::kColorVertexShader);
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, test::kColorFragmentShader);
        rhi::GraphicsPipelineDesc desc = test::color_pipeline(vertex, fragment);
        const rhi::PipelineHandle opaque = device.create_graphics_pipeline(desc);
        desc.blend = rhi::BlendMode::StraightAlpha;
        const rhi::PipelineHandle blended = device.create_graphics_pipeline(desc);
        rhi::GraphicsPipelineDesc auxiliary = desc;
        auxiliary.auxiliary_color_attachment_format = rhi::Format::R32G32_UINT;
        CHECK_THROWS_AS(device.create_graphics_pipeline(auxiliary), std::invalid_argument);

        const rhi::BufferHandle indices =
            device.create_buffer({.size = sizeof(test::kQuadIndices),
                                  .usage = rhi::BufferUsage::IndexBuffer,
                                  .memory = rhi::MemoryUsage::CpuToGpu});
        device.upload_buffer_data(indices, 0, test::kQuadIndices.data(),
                                  sizeof(test::kQuadIndices));
        // One vertex buffer per frame slot, written while the frame records.
        std::vector<rhi::BufferHandle> ring(slots);
        for (rhi::BufferHandle& buffer : ring) {
            buffer = device.create_buffer({.size = kQuadsPerFrame * sizeof(ColorQuad),
                                           .usage = rhi::BufferUsage::VertexBuffer,
                                           .memory = rhi::MemoryUsage::CpuToGpu});
        }
        const auto write = [&](rhi::CommandList& cmd, std::span<const ColorQuad> quads) {
            REQUIRE(quads.size() <= kQuadsPerFrame);
            device.upload_buffer_data(ring.at(cmd.frame_slot()), 0, quads.data(),
                                      quads.size_bytes());
        };
        const auto draw = [&](rhi::CommandList& cmd, rhi::PipelineHandle pipeline,
                              std::size_t quad) {
            cmd.bind_pipeline(pipeline);
            const rhi::BufferHandle buffer = ring.at(cmd.frame_slot());
            const std::uint64_t offset = quad * sizeof(ColorQuad);
            cmd.bind_vertex_buffers(0, {&buffer, 1}, {&offset, 1});
            cmd.bind_index_buffer(indices);
            cmd.draw_indexed(6);
        };

        const rhi::ImageHandle target = bench.target(kSize);
        // One frame into `image`, cleared to blue, with `record` inside the rendering.
        const auto render_into = [&](rhi::ImageHandle image,
                                     const std::function<void(rhi::CommandList&)>& record) {
            return bench.draw_into({.color_image = image, .clear_color = kBlue}, record);
        };
        const auto mismatches =
            [&](rhi::ImageHandle image,
                const std::function<Rgba(std::uint32_t, std::uint32_t)>& expected) {
                return bench.mismatches(image, kSize, expected);
            };
        const auto inside = [](std::uint32_t x, std::uint32_t y, const ScissorRect& rect) {
            return x >= rect.x && x < rect.x + rect.width && y >= rect.y &&
                   y < rect.y + rect.height;
        };
        const Rgba blue = srgb(kBlue);
        const Rgba green = srgb(kGreen);
        // Half red straight over opaque blue, blended in linear space: alpha 0.5 + 1 * 0.5.
        const Rgba red_over_blue = srgb({0.5F, 0.0F, 0.5F, 1.0F});

        SECTION("straight alpha blends inside the scissor and independent draws clip apart") {
            constexpr ScissorRect kBlend{.x = 4, .y = 4, .width = 8, .height = 8};
            constexpr ScissorRect kCorner{.x = 0, .y = 0, .width = 2, .height = 3};
            const std::array<ColorQuad, 2> quads{full_quad(kHalfRed), full_quad(kGreen)};
            REQUIRE(render_into(target, [&](rhi::CommandList& cmd) {
                write(cmd, quads);
                cmd.set_scissor(kBlend);
                draw(cmd, blended, 0);
                cmd.set_scissor(kCorner);
                draw(cmd, opaque, 1);
            }));
            CHECK(mismatches(target, [&](std::uint32_t x, std::uint32_t y) {
                      if (inside(x, y, kCorner)) {
                          return green;
                      }
                      return inside(x, y, kBlend) ? red_over_blue : blue;
                  }) == "none");

            // The next rendering starts on the whole area again, and the opaque default still
            // replaces the colour, alpha included.
            const std::array<ColorQuad, 1> half_red{full_quad(kHalfRed)};
            REQUIRE(render_into(target, [&](rhi::CommandList& cmd) {
                write(cmd, half_red);
                draw(cmd, opaque, 0);
            }));
            CHECK(mismatches(target, [&](std::uint32_t, std::uint32_t) {
                      return srgb(kHalfRed);
                  }) == "none");
        }

        SECTION("empty, outside and invalid rectangles draw nothing") {
            constexpr ScissorRect kEdge{.x = 12, .y = 0, .width = 100, .height = 4};
            const std::array<ColorQuad, 1> quads{full_quad(kGreen)};
            REQUIRE(render_into(target, [&](rhi::CommandList& cmd) {
                write(cmd, quads);
                cmd.set_scissor({.x = 3, .y = 3, .width = 0, .height = 0});
                draw(cmd, opaque, 0);
                cmd.set_scissor({.x = 20, .y = 20, .width = 5, .height = 5});
                draw(cmd, opaque, 0);
                // Clipped to the right edge of the target.
                cmd.set_scissor(kEdge);
                draw(cmd, opaque, 0);
                // Refused, so the clipped rectangle stays.
                CHECK_THROWS_AS(cmd.set_scissor({.x = ~std::uint32_t{0}, .width = 2, .height = 2}),
                                std::invalid_argument);
                draw(cmd, blended, 0);
            }));
            CHECK(mismatches(target, [&](std::uint32_t x, std::uint32_t y) {
                      return inside(x, y, {.x = 12, .y = 0, .width = 4, .height = 4}) ? green
                                                                                      : blue;
                  }) == "none");
            REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
                CHECK_THROWS_AS(cmd.set_scissor(rhi::kWholeRenderArea), std::logic_error);
            }));
        }

        SECTION("frame slots never hand out data a frame in flight still reads") {
            // No readback between the frames, so several are in flight at once. Each writes its
            // own colour into its slot's buffer and draws it into its own image.
            const std::size_t frames = std::size_t{4} * slots;
            std::vector<rhi::ImageHandle> images(frames);
            std::vector<std::uint32_t> taken;
            const auto color_of = [&](std::size_t frame) {
                const float t = static_cast<float>(frame + 1) / static_cast<float>(frames + 1);
                return std::array<float, 4>{t, 1.0F - t, 0.25F, 1.0F};
            };
            const auto run = [&](std::size_t frame) {
                images[frame] = bench.target(kSize);
                const std::array<ColorQuad, 1> quads{full_quad(color_of(frame))};
                return render_into(images[frame], [&](rhi::CommandList& cmd) {
                    taken.push_back(cmd.frame_slot());
                    if (rhi::CommandList* async = cmd.async_compute()) {
                        CHECK(async->frame_slot() == cmd.frame_slot());
                    }
                    write(cmd, quads);
                    draw(cmd, opaque, 0);
                });
            };
            for (std::size_t frame = 0; frame < frames / 2; ++frame) {
                REQUIRE(run(frame));
            }
            // A frame that writes its slot and fails still takes the slot; the next ones go on.
            std::uint32_t failed_slot = 0;
            const std::array<ColorQuad, 1> garbage{full_quad({1.0F, 1.0F, 1.0F, 1.0F})};
            CHECK_THROWS_AS(device.render_frame([&](rhi::CommandList& cmd) {
                failed_slot = cmd.frame_slot();
                taken.push_back(failed_slot);
                write(cmd, garbage);
                throw std::runtime_error("injected");
            }),
                            std::runtime_error);
            for (std::size_t frame = frames / 2; frame < frames; ++frame) {
                REQUIRE(run(frame));
            }
            for (std::size_t i = 1; i < taken.size(); ++i) {
                const std::uint32_t next = taken[i - 1] + 1;
                CHECK(taken[i] == (next == slots ? 0 : next));
            }
            for (std::size_t frame = 0; frame < frames; ++frame) {
                INFO("frame " << frame);
                const Rgba expected = srgb(color_of(frame));
                CHECK(mismatches(images[frame],
                                 [&](std::uint32_t, std::uint32_t) { return expected; }) == "none");
                device.destroy_image(images[frame]);
            }
            CHECK(device.run_compute_job([](rhi::CommandList& cmd) {
                CHECK_THROWS_AS(static_cast<void>(cmd.frame_slot()), std::logic_error);
                CHECK_THROWS_AS(cmd.set_scissor(rhi::kWholeRenderArea), std::logic_error);
            }));
        }

        device.destroy_image(target);
        for (const rhi::BufferHandle buffer : ring) {
            device.destroy_buffer(buffer);
        }
        device.destroy_buffer(indices);
        device.destroy_pipeline(blended);
        device.destroy_pipeline(opaque);
        device.wait_idle();
    }
    log.check_clean();
}
