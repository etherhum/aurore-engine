// Hidden: it needs a real Vulkan GPU and the validation layers, which CI does not have (KI-0001).
// Run it with `aurore_tests "[gpu]"`. The UI drawing primitives of ADR-0047 Decision 3
// (0047:T011): straight-alpha blending, dynamic scissors and the frame slot, read back from the
// GPU.

#include <aurore/platform/window.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/shader_system/shader_compiler.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "log_capture.hpp"
#include "test_scratch.hpp"

using namespace aurore;
using rhi::ScissorRect;

namespace {

constexpr std::uint32_t kSize = 16;
constexpr std::size_t kQuadsPerFrame = 8;

struct Vertex {
    float x = 0.0F;
    float y = 0.0F;
    std::array<float, 4> color{};
};
using Quad = std::array<Vertex, 4>;
using Rgba = std::array<std::uint8_t, 4>;

// The whole target in normalized device coordinates, in one colour.
Quad full_quad(const std::array<float, 4>& color) {
    return {Vertex{-1.0F, -1.0F, color}, Vertex{1.0F, -1.0F, color}, Vertex{-1.0F, 1.0F, color},
            Vertex{1.0F, 1.0F, color}};
}

std::uint8_t unorm(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
}
// What an sRGB attachment stores for a linear colour.
Rgba srgb(const std::array<float, 4>& linear) {
    const auto encode = [](float c) {
        return unorm(c <= 0.0031308F ? c * 12.92F : (1.055F * std::pow(c, 1.0F / 2.4F)) - 0.055F);
    };
    return {encode(linear[0]), encode(linear[1]), encode(linear[2]), unorm(linear[3])};
}

// Within one step per channel: the GPU rounds the conversions its own way.
bool near(const Rgba& actual, const Rgba& expected) {
    for (std::size_t c = 0; c < 4; ++c) {
        if (std::abs(int{actual[c]} - int{expected[c]}) > 1) {
            return false;
        }
    }
    return true;
}

std::filesystem::path scratch() {
    const std::filesystem::path dir = test::process_scratch_root() / "ui_draws";
    std::filesystem::create_directories(dir);
    return dir;
}

shader_system::CompiledShader compile(const char* name, rhi::ShaderStage stage,
                                      const char* source) {
    const std::filesystem::path path = scratch() / name;
    std::ofstream(path) << source;
    shader_system::CompileRequest request;
    request.format = rhi::ShaderFormat::Spirv;
    request.source_path = path;
    request.stage = stage;
    request.intermediate_dir = scratch();
    return shader_system::compile(request);
}

constexpr const char* kVertexShader = R"(
struct VertexOutput {
    float4 position : SV_Position;
    float4 color : COLOR0;
};
[shader("vertex")] VertexOutput main(float2 position : POSITION, float4 color : COLOR0) {
    VertexOutput output;
    output.position = float4(position, 0.0, 1.0);
    output.color = color;
    return output;
}
)";
constexpr const char* kFragmentShader = R"(
[shader("fragment")] float4 main(float4 color : COLOR0) : SV_Target {
    return color;
}
)";

constexpr std::array<float, 4> kBlue{0.0F, 0.0F, 1.0F, 1.0F};
constexpr std::array<float, 4> kHalfRed{1.0F, 0.0F, 0.0F, 0.5F};
constexpr std::array<float, 4> kGreen{0.0F, 1.0F, 0.0F, 1.0F};

} // namespace

TEST_CASE("UI draws blend, clip and reuse frame slots on the GPU", "[.][gpu][rhi]") {
    const test::LogCapture validation("VulkanValidation");
    const test::LogCapture rhi_log("RHI");
    const shader_system::CompiledShader vertex =
        compile("ui.vert.slang", rhi::ShaderStage::Vertex, kVertexShader);
    const shader_system::CompiledShader fragment =
        compile("ui.frag.slang", rhi::ShaderStage::Fragment, kFragmentShader);
    REQUIRE_FALSE(vertex.bytes.empty());
    REQUIRE_FALSE(fragment.bytes.empty());

    platform::InputSystem input;
    const std::unique_ptr<platform::Window> window =
        platform::Window::create({.width = 320, .height = 180, .hidden = true}, input);
    {
        const std::unique_ptr<rhi::Device> device =
            rhi::Device::create({.window = window->native_window(),
                                 .width = window->pixel_size().width,
                                 .height = window->pixel_size().height,
                                 .enable_validation = true});
        const std::uint32_t slots = device->frames_in_flight();
        REQUIRE(slots >= 1);

        rhi::GraphicsPipelineDesc desc{};
        desc.vertex_shader = vertex.module_desc();
        desc.fragment_shader = fragment.module_desc();
        desc.vertex_input = {
            .bindings = {{.binding = 0, .stride = sizeof(Vertex)}},
            .attributes = {{.location = 0, .format = rhi::Format::R32G32_SFLOAT, .offset = 0},
                           {.location = 1,
                            .format = rhi::Format::R32G32B32A32_SFLOAT,
                            .offset = offsetof(Vertex, color)}}};
        desc.color_attachment_format = rhi::Format::R8G8B8A8_SRGB;
        const rhi::PipelineHandle opaque = device->create_graphics_pipeline(desc);
        desc.blend = rhi::BlendMode::StraightAlpha;
        const rhi::PipelineHandle blended = device->create_graphics_pipeline(desc);
        rhi::GraphicsPipelineDesc auxiliary = desc;
        auxiliary.auxiliary_color_attachment_format = rhi::Format::R32G32_UINT;
        CHECK_THROWS_AS(device->create_graphics_pipeline(auxiliary), std::invalid_argument);

        const std::array<std::uint32_t, 6> quad_indices{0, 1, 2, 2, 1, 3};
        const rhi::BufferHandle indices =
            device->create_buffer({.size = sizeof(quad_indices),
                                   .usage = rhi::BufferUsage::IndexBuffer,
                                   .memory = rhi::MemoryUsage::CpuToGpu});
        device->upload_buffer_data(indices, 0, quad_indices.data(), sizeof(quad_indices));
        // One vertex buffer per frame slot, written while the frame records.
        std::vector<rhi::BufferHandle> ring(slots);
        for (rhi::BufferHandle& buffer : ring) {
            buffer = device->create_buffer({.size = kQuadsPerFrame * sizeof(Quad),
                                            .usage = rhi::BufferUsage::VertexBuffer,
                                            .memory = rhi::MemoryUsage::CpuToGpu});
        }
        const auto write = [&](rhi::CommandList& cmd, std::span<const Quad> quads) {
            REQUIRE(quads.size() <= kQuadsPerFrame);
            device->upload_buffer_data(ring.at(cmd.frame_slot()), 0, quads.data(),
                                       quads.size_bytes());
        };
        const auto draw = [&](rhi::CommandList& cmd, rhi::PipelineHandle pipeline,
                              std::size_t quad) {
            cmd.bind_pipeline(pipeline);
            const rhi::BufferHandle buffer = ring.at(cmd.frame_slot());
            const std::uint64_t offset = quad * sizeof(Quad);
            cmd.bind_vertex_buffers(0, {&buffer, 1}, {&offset, 1});
            cmd.bind_index_buffer(indices);
            cmd.draw_indexed(6);
        };

        const auto create_target = [&] {
            return device->create_image({.width = kSize,
                                         .height = kSize,
                                         .format = rhi::Format::R8G8B8A8_SRGB,
                                         .usage = rhi::ImageUsage::ColorAttachment |
                                                  rhi::ImageUsage::Sampled |
                                                  rhi::ImageUsage::TransferSrc});
        };
        const rhi::ImageHandle target = create_target();
        rhi::ResourceState target_state = rhi::ResourceState::Undefined;
        // One frame into `image`, cleared to blue, with `record` inside the rendering.
        const auto render_into = [&](rhi::ImageHandle image, rhi::ResourceState& state,
                                     const std::function<void(rhi::CommandList&)>& record) {
            return device->render_frame([&](rhi::CommandList& cmd) {
                cmd.transition_image(image, state, rhi::ResourceState::ColorAttachmentWrite);
                cmd.begin_offscreen_rendering({.color_image = image, .clear_color = kBlue});
                record(cmd);
                cmd.end_rendering();
                cmd.transition_image(image, rhi::ResourceState::ColorAttachmentWrite,
                                     rhi::ResourceState::ShaderReadOnly);
                state = rhi::ResourceState::ShaderReadOnly;
            });
        };
        const auto pixels = [&](rhi::ImageHandle image) {
            return device->read_image_rgba8_sync(image, 0, 0, kSize, kSize).value_or({});
        };
        // The pixels of `image` that differ from `expected(x, y)`.
        const auto mismatches =
            [&](rhi::ImageHandle image,
                const std::function<Rgba(std::uint32_t, std::uint32_t)>& expected) {
                const std::vector<std::uint8_t> read = pixels(image);
                REQUIRE(read.size() == std::size_t{kSize} * kSize * 4);
                std::vector<std::string> wrong;
                for (std::uint32_t y = 0; y < kSize; ++y) {
                    for (std::uint32_t x = 0; x < kSize; ++x) {
                        const std::size_t at = (std::size_t{y} * kSize + x) * 4;
                        const Rgba actual{read[at], read[at + 1], read[at + 2], read[at + 3]};
                        if (!near(actual, expected(x, y))) {
                            wrong.push_back(
                                std::to_string(x) + "," + std::to_string(y) + "=" +
                                std::to_string(actual[0]) + "/" + std::to_string(actual[1]) + "/" +
                                std::to_string(actual[2]) + "/" + std::to_string(actual[3]));
                        }
                    }
                }
                return wrong;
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
            const std::array<Quad, 2> quads{full_quad(kHalfRed), full_quad(kGreen)};
            REQUIRE(render_into(target, target_state, [&](rhi::CommandList& cmd) {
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
                  }).empty());

            // The next rendering starts on the whole area again, and the opaque default still
            // replaces the colour, alpha included.
            const std::array<Quad, 1> half_red{full_quad(kHalfRed)};
            REQUIRE(render_into(target, target_state, [&](rhi::CommandList& cmd) {
                write(cmd, half_red);
                draw(cmd, opaque, 0);
            }));
            CHECK(mismatches(target, [&](std::uint32_t, std::uint32_t) {
                      return srgb(kHalfRed);
                  }).empty());
        }

        SECTION("empty, outside and invalid rectangles draw nothing") {
            constexpr ScissorRect kEdge{.x = 12, .y = 0, .width = 100, .height = 4};
            const std::array<Quad, 1> quads{full_quad(kGreen)};
            REQUIRE(render_into(target, target_state, [&](rhi::CommandList& cmd) {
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
                  }).empty());
            REQUIRE(device->render_frame([&](rhi::CommandList& cmd) {
                CHECK_THROWS_AS(cmd.set_scissor(rhi::kWholeRenderArea), std::logic_error);
            }));
        }

        SECTION("frame slots never hand out data a frame in flight still reads") {
            // No readback between the frames, so several are in flight at once. Each writes its
            // own colour into its slot's buffer and draws it into its own image.
            const std::size_t frames = std::size_t{4} * slots;
            std::vector<rhi::ImageHandle> images(frames);
            std::vector<rhi::ResourceState> states(frames, rhi::ResourceState::Undefined);
            std::vector<std::uint32_t> taken;
            const auto color_of = [&](std::size_t frame) {
                const float t = static_cast<float>(frame + 1) / static_cast<float>(frames + 1);
                return std::array<float, 4>{t, 1.0F - t, 0.25F, 1.0F};
            };
            const auto run = [&](std::size_t frame) {
                images[frame] = create_target();
                const std::array<Quad, 1> quads{full_quad(color_of(frame))};
                return render_into(images[frame], states[frame], [&](rhi::CommandList& cmd) {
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
            const std::array<Quad, 1> garbage{full_quad({1.0F, 1.0F, 1.0F, 1.0F})};
            CHECK_THROWS_AS(device->render_frame([&](rhi::CommandList& cmd) {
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
                CHECK(taken[i] == (taken[i - 1] + 1) % slots);
            }
            for (std::size_t frame = 0; frame < frames; ++frame) {
                INFO("frame " << frame);
                const Rgba expected = srgb(color_of(frame));
                CHECK(mismatches(images[frame], [&](std::uint32_t, std::uint32_t) {
                          return expected;
                      }).empty());
                device->destroy_image(images[frame]);
            }
            CHECK(device->run_compute_job([](rhi::CommandList& cmd) {
                CHECK_THROWS_AS(static_cast<void>(cmd.frame_slot()), std::logic_error);
                CHECK_THROWS_AS(cmd.set_scissor(rhi::kWholeRenderArea), std::logic_error);
            }));
        }

        device->destroy_image(target);
        for (const rhi::BufferHandle buffer : ring) {
            device->destroy_buffer(buffer);
        }
        device->destroy_buffer(indices);
        device->destroy_pipeline(blended);
        device->destroy_pipeline(opaque);
        device->wait_idle();
    }
    CHECK(rhi_log.count("validation=true") == 1);
    CHECK(validation.count("[error]") == 0);
    CHECK(validation.count("[warning]") == 0);
}
