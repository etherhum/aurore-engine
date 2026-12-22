// Hidden: it needs a real Vulkan GPU and the validation layers, which CI does not have (KI-0001).
// Run it with `aurore_tests "[gpu]"`.

#include <aurore/platform/window.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>
#include <vector>

#include "log_capture.hpp"

using namespace aurore;
using namespace aurore::render_graph;
using State = rhi::ResourceState;

TEST_CASE("a graph's barriers, targets and transients are valid on the GPU",
          "[.][gpu][render_graph]") {
    const TransientMode mode =
        GENERATE(TransientMode::Aliased, TransientMode::Pooled, TransientMode::Clobbered);
    const bool async_compute = GENERATE(false, true);
    CAPTURE(transient_mode_name(mode), async_compute);
    const test::LogCapture validation("VulkanValidation");
    const test::LogCapture rhi_log("RHI");
    platform::InputSystem input;
    const std::unique_ptr<platform::Window> window =
        platform::Window::create({.width = 320, .height = 180, .hidden = true}, input);
    {
        const std::unique_ptr<rhi::Device> device =
            rhi::Device::create({.window = window->native_window(),
                                 .width = window->pixel_size().width,
                                 .height = window->pixel_size().height,
                                 .enable_validation = true});
        constexpr std::uint32_t kSize = 16;
        const rhi::ImageHandle output = device->create_image(
            {.width = kSize,
             .height = kSize,
             .format = rhi::Format::R8G8B8A8_SRGB,
             .usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled |
                      rhi::ImageUsage::TransferSrc});
        State output_state = State::Undefined;
        TransientPool pool(*device, mode, async_compute);

        // Frame 0 clears the output to red; the later frames only load it.
        for (std::uint32_t frame = 0; frame < 2 * device->frames_in_flight() + 1; ++frame) {
            REQUIRE(device->render_frame([&](rhi::CommandList& cmd) {
                pool.begin_frame();
                RenderGraph graph(pool);
                const GraphImageHandle target =
                    graph.import_image("output", {.image = output, .initial_state = output_state});
                const GraphImageHandle hdr = graph.create_image(
                    "hdr",
                    {.width = kSize, .height = kSize, .format = rhi::Format::R16G16B16A16_SFLOAT});
                const GraphImageHandle ids = graph.create_image(
                    "ids", {.width = kSize, .height = kSize, .format = rhi::Format::R32G32_UINT});
                const GraphImageHandle depth = graph.create_image(
                    "depth", {.width = kSize, .height = kSize, .format = rhi::Format::D32_SFLOAT});
                const GraphImageHandle cascades =
                    graph.create_image("cascades", {.width = kSize,
                                                    .height = kSize,
                                                    .format = rhi::Format::D32_SFLOAT,
                                                    .array_layers = 2});
                const GraphImageHandle volume = graph.create_image(
                    "volume",
                    {.width = kSize, .height = kSize, .format = rhi::Format::R16G16B16A16_SFLOAT});
                const GraphBufferHandle arguments = graph.create_buffer("arguments", {.size = 64});

                for (std::uint32_t layer = 0; layer < 2; ++layer) {
                    graph.add_pass(
                        {.name = "cascade", .depth = {{.image = cascades, .layer = layer}}});
                }
                // On the second queue when there is one, beside the cascades and the chain.
                graph.add_pass({.name = "write",
                                .kind = PassKind::AsyncCompute,
                                .images = {{.image = volume, .usage = Usage::ComputeWrite}},
                                .buffers = {{.buffer = arguments, .usage = Usage::ComputeWrite}}});
                graph.add_pass(
                    {.name = "update",
                     .kind = PassKind::Compute,
                     .images = {{.image = volume, .usage = Usage::ComputeReadWrite},
                                {.image = cascades, .usage = Usage::ComputeRead}},
                     .buffers = {{.buffer = arguments, .usage = Usage::ComputeReadWrite}}});
                graph.add_pass(
                    {.name = "scene",
                     .color = {{.image = hdr}},
                     .auxiliary = {{.image = ids, .clear = {7, 0, 0, 0}}},
                     .depth = {{.image = depth}},
                     .images = {{.image = cascades}, {.image = volume}},
                     .buffers = {{.buffer = arguments, .usage = Usage::IndirectArgument}}});
                graph.add_pass({.name = "overlay",
                                .color = {{.image = hdr, .load = rhi::LoadOp::Load}},
                                .depth = {{.image = depth, .load = rhi::LoadOp::Load}}});
                graph.add_pass(
                    {.name = "output",
                     .color = {{.image = target,
                                .load = frame == 0 ? rhi::LoadOp::Clear : rhi::LoadOp::Load,
                                .clear = {1.0F, 0.0F, 0.0F, 1.0F}}},
                     .images = {{.image = hdr}}});
                // Every second link of the chain reuses the memory of the first one, whatever its
                // format; the buffer and the depth array fall where earlier resources ended.
                GraphImageHandle link = hdr;
                for (const rhi::Format format :
                     {rhi::Format::R8G8B8A8_UNORM, rhi::Format::R16G16B16A16_SFLOAT,
                      rhi::Format::R8G8B8A8_UNORM, rhi::Format::R16G16B16A16_SFLOAT}) {
                    const GraphImageHandle next = graph.create_image(
                        "link", {.width = kSize, .height = kSize, .format = format});
                    graph.add_pass({.name = "chain",
                                    .color = {{.image = next, .load = rhi::LoadOp::Discard}},
                                    .images = {{.image = link}},
                                    .never_cull = true});
                    link = next;
                }
                const GraphBufferHandle late = graph.create_buffer("late", {.size = 4096});
                const GraphImageHandle late_depth =
                    graph.create_image("late depth", {.width = kSize,
                                                      .height = kSize,
                                                      .format = rhi::Format::D32_SFLOAT,
                                                      .array_layers = 2});
                graph.add_pass({.name = "late buffer",
                                .kind = PassKind::AsyncCompute,
                                .buffers = {{.buffer = late, .usage = Usage::ComputeWrite}},
                                .never_cull = true});
                for (std::uint32_t layer = 0; layer < 2; ++layer) {
                    graph.add_pass({.name = "late layer",
                                    .depth = {{.image = late_depth, .layer = layer}},
                                    .never_cull = true});
                }
                graph.add_pass({.name = "window",
                                .color = {{.image = graph.import_swapchain_image()}},
                                .images = {{.image = target}}});
                graph.compile();
                CHECK(graph.compiled_passes().size() == 15);
                CHECK(std::ranges::count_if(graph.compiled_passes(), &CompiledPass::async) ==
                      (async_compute && device->capabilities().async_compute ? 2 : 0));
                graph.execute(cmd);
            }));
            output_state = State::ShaderReadOnly;
            const std::vector<std::uint8_t> red{255, 0, 0, 255};
            CHECK(device->read_image_rgba8_sync(output, 0, 0, 1, 1)
                      .value_or(std::vector<std::uint8_t>{}) == red);
        }
        pool.begin_frame();
        const TransientMemory memory = pool.last_frame_memory();
        CHECK(memory.requested_bytes > 0);
        if (mode == TransientMode::Pooled) {
            CHECK(memory.allocated_bytes == memory.requested_bytes);
        } else {
            CHECK(memory.allocated_bytes < memory.requested_bytes);
        }
        device->destroy_image(output);
        device->wait_idle();
    }
    CHECK(rhi_log.count("validation=true") == 1);
    CHECK(validation.count("[error]") == 0);
    CHECK(validation.count("[warning]") == 0);
}
