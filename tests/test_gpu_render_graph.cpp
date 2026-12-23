// The render graph and its barriers on a real GPU. Hidden (gpu_bench.hpp); run it with
// `aurore_gpu_tests "[gpu]"`.

#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <span>
#include <vector>

#include "gpu_bench.hpp"

using namespace aurore;
using namespace aurore::render_graph;
using State = rhi::ResourceState;

TEST_CASE("a graph's barriers, targets and transients are valid on the GPU",
          "[.][gpu][render_graph]") {
    const TransientMode mode =
        GENERATE(TransientMode::Aliased, TransientMode::Pooled, TransientMode::Clobbered);
    const bool async_compute = GENERATE(false, true);
    CAPTURE(transient_mode_name(mode), async_compute);
    const test::GpuLog log;
    {
        const test::GpuBench bench;
        rhi::Device& device = bench.device();
        constexpr std::uint32_t kSize = 16;
        const rhi::ImageHandle output = bench.target(kSize);
        State output_state = State::Undefined;
        TransientPool pool(device, mode, async_compute);

        // Frame 0 clears the output to red; the later frames only load it.
        for (std::uint32_t frame = 0; frame < 2 * device.frames_in_flight() + 1; ++frame) {
            REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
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
                                // Black would show a load that cleared.
                                .clear = {frame == 0 ? 1.0F : 0.0F, 0.0F, 0.0F, 1.0F}}},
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
                      (async_compute && device.capabilities().async_compute ? 2 : 0));
                graph.execute(cmd);
            }));
            output_state = State::ShaderReadOnly;
            const std::vector<std::uint8_t> red{255, 0, 0, 255};
            CHECK(device.read_image_rgba8_sync(output, 0, 0, 1, 1)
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
        device.destroy_image(output);
        device.wait_idle();
    }
    log.check_clean();
}

TEST_CASE("an indirect draw reads the arguments a shader wrote", "[.][gpu][rhi]") {
    const test::GpuLog log;
    {
        test::GpuBench bench;
        rhi::Device& device = bench.device();
        constexpr std::uint32_t kSize = 16;
        constexpr std::array<float, 4> kBlue{0.0F, 0.0F, 1.0F, 1.0F};
        constexpr std::array<float, 4> kGreen{0.0F, 1.0F, 0.0F, 1.0F};
        // The buffer first draws nothing. The shader asks for the second quad.
        const std::array<test::ColorQuad, 2> quads{
            test::color_quad(-1.0F, -1.0F, 0.0F, 1.0F, {1.0F, 0.0F, 0.0F, 1.0F}),
            test::color_quad(0.0F, -1.0F, 1.0F, 1.0F, kGreen)};
        const std::array<std::uint32_t, 5> nothing{};
        const rhi::BufferHandle vertices =
            bench.buffer(std::as_bytes(std::span(quads)), rhi::BufferUsage::VertexBuffer);
        const rhi::BufferHandle indices = bench.buffer(std::as_bytes(std::span(test::kQuadIndices)),
                                                       rhi::BufferUsage::IndexBuffer);
        const rhi::BufferHandle arguments =
            bench.buffer(std::as_bytes(std::span(nothing)), rhi::BufferUsage::IndirectBuffer);
        const rhi::PipelineHandle write = bench.compute_pipeline(R"(
struct PassResources { RWStructuredBuffer<uint> arguments; };
ParameterBlock<PassResources> pass;
static const uint kRecord[5] = { 6, 1, 0, 4, 0 };
[shader("compute")][numthreads(5, 1, 1)] void main(uint3 id : SV_DispatchThreadID) {
    pass.arguments[id.x] = kRecord[id.x];
}
)");
        const auto vertex = bench.compile(rhi::ShaderStage::Vertex, test::kColorVertexShader);
        const auto fragment = bench.compile(rhi::ShaderStage::Fragment, test::kColorFragmentShader);
        const rhi::PipelineHandle draw =
            device.create_graphics_pipeline(test::color_pipeline(vertex, fragment));
        const rhi::ImageHandle target = bench.target(kSize);
        REQUIRE(bench.draw_into(
            {.color_image = target, .clear_color = kBlue},
            [&](rhi::CommandList& cmd) {
                cmd.bind_pipeline(draw);
                cmd.bind_vertex_buffer(vertices);
                cmd.bind_index_buffer(indices);
                cmd.draw_indexed_indirect(arguments, 0, 1, rhi::kDrawIndexedIndirectCommandSize);
            },
            [&](rhi::CommandList& cmd) {
                cmd.bind_pipeline(write);
                cmd.bind_group(write, "pass",
                               {{"arguments", rhi::BufferRange{.buffer = arguments}}});
                cmd.dispatch(1, 1, 1);
                cmd.memory_barrier(State::ComputeWrite, State::IndirectArgumentRead);
            }));
        CHECK(bench.mismatches(target, kSize, [&](std::uint32_t x, std::uint32_t) {
            return test::srgb(x < kSize / 2 ? kBlue : kGreen);
        }) == "none");
        for (const rhi::BufferHandle buffer : {vertices, indices, arguments}) {
            device.destroy_buffer(buffer);
        }
        device.destroy_image(target);
        device.destroy_pipeline(write);
        device.destroy_pipeline(draw);
    }
    log.check_clean();
}
