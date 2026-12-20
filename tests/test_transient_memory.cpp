// The shared memory of transient resources (0045:T005a): placement, aliasing barriers and the debug
// modes, on a device that checks every place.

#include <aurore/render_graph/graph.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include "counting_device.hpp"

using namespace aurore;
using namespace aurore::render_graph;
using State = rhi::ResourceState;
using Memory = std::vector<rhi::AliasingBarrier>;

namespace {

constexpr std::uint64_t kSize = 64 * 32 * 8; // CountingDevice::memory_requirements
constexpr TransientImageDesc kColor{
    .width = 64, .height = 32, .format = rhi::Format::R16G16B16A16_SFLOAT};

struct Frame {
    test::CountingDevice device;
    TransientPool pool;
    std::vector<rhi::ImageHandle> images{};
    std::vector<rhi::BufferHandle> buffers{};

    explicit Frame(TransientMode mode = TransientMode::Aliased) : pool(device, mode) {
        device.enable_frames(true);
    }
    const test::CountingDevice::FrameCommandList&
    run(const std::function<void(RenderGraph&)>& build) {
        pool.begin_frame();
        RenderGraph graph(pool);
        build(graph);
        graph.compile();
        device.render_frame([&](rhi::CommandList& cmd) { graph.execute(cmd); });
        return device.last_frame();
    }
    // Four images, each drawn from the one before: the first and the third are never alive
    // together, nor are the second and the fourth.
    const test::CountingDevice::FrameCommandList& chain(std::uint32_t width = 64) {
        return run([&](RenderGraph& graph) {
            std::vector<GraphImageHandle> links;
            TransientImageDesc desc = kColor;
            desc.width = width;
            for (std::size_t i = 0; i < 4; ++i) {
                links.push_back(graph.create_image("link", desc));
                PassDesc pass{.name = "draw", .color = {{.image = links[i]}}, .never_cull = true};
                if (i > 0) {
                    pass.images = {{.image = links[i - 1]}};
                }
                pass.execute = [&, i, link = links[i]](rhi::CommandList&) {
                    images.resize(4);
                    images[i] = graph.image(link);
                };
                graph.add_pass(std::move(pass));
            }
        });
    }
    [[nodiscard]] std::uint64_t offset(std::size_t image) const {
        return device.place(images.at(image)).offset;
    }
};

} // namespace

TEST_CASE("transients that are never alive together share memory", "[render_graph]") {
    Frame f;
    const auto& first = f.chain();
    CHECK(f.device.memory_sizes() == std::vector{2 * kSize});
    CHECK(f.offset(0) == f.offset(2));
    CHECK(f.offset(1) == f.offset(3));
    CHECK(f.offset(0) != f.offset(1));
    // The same place and description: one image.
    CHECK(f.images[0] == f.images[2]);

    // The third link takes over what the second pass last read, and drops it.
    REQUIRE(first.barrier_batches.size() == 4);
    CHECK(first.barrier_batches[0].memory.empty());
    const auto& third = first.barrier_batches[2].images;
    const auto taken = std::ranges::find(third, f.images[2], &rhi::ImageBarrier::image);
    REQUIRE(taken != third.end());
    CHECK(taken->before == State::ShaderReadOnly);
    CHECK(taken->after == State::ColorAttachmentWrite);
    CHECK(taken->discard);

    // The next frame waits for the last uses of this one and creates nothing.
    const std::size_t created = f.device.images_created();
    const auto& second = f.chain();
    CHECK(second.barrier_batches[0].images.at(0).before == State::ShaderReadOnly);
    CHECK(second.barrier_batches[0].images.at(0).discard);
    CHECK(f.device.images_created() == created);
    f.pool.begin_frame();
    CHECK(f.pool.last_frame_memory().requested_bytes == 4 * kSize);
    CHECK(f.pool.last_frame_memory().allocated_bytes == 2 * kSize);
}

TEST_CASE("a transient placed over another resource waits with a memory barrier",
          "[render_graph]") {
    Frame f;
    const auto build = [&](RenderGraph& graph) {
        const GraphImageHandle big = graph.create_image("big", kColor);
        const GraphImageHandle kept = graph.create_image(
            "kept", {.width = 8, .height = 8, .format = rhi::Format::R16G16B16A16_SFLOAT});
        const GraphBufferHandle list = graph.create_buffer("list", {.size = 1000});
        const GraphImageHandle cascades = graph.create_image(
            "cascades",
            {.width = 16, .height = 16, .format = rhi::Format::D32_SFLOAT, .array_layers = 2});
        graph.add_pass({.name = "big", .color = {{.image = big}}, .never_cull = true});
        graph.add_pass({.name = "read",
                        .color = {{.image = kept}},
                        .images = {{.image = big}},
                        .never_cull = true});
        graph.add_pass({.name = "list",
                        .kind = PassKind::Compute,
                        .images = {{.image = kept, .usage = Usage::ComputeRead}},
                        .buffers = {{.buffer = list, .usage = Usage::ComputeWrite}},
                        .never_cull = true});
        graph.add_pass({.name = "layer 0", .depth = {{.image = cascades}}, .never_cull = true});
        graph.add_pass(
            {.name = "layer 1", .depth = {{.image = cascades, .layer = 1}}, .never_cull = true});
        graph.add_pass({.name = "collect",
                        .color = {{.image = graph.import_swapchain_image()}},
                        .images = {{.image = cascades}},
                        .buffers = {{.buffer = list, .usage = Usage::IndirectArgument}},
                        .execute = [&f, &graph, big, kept, cascades, list](rhi::CommandList&) {
                            f.images = {graph.image(big), graph.image(kept), graph.image(cascades)};
                            f.buffers = {graph.buffer(list)};
                        }});
    };
    const auto& frame = f.run(build);
    // The largest first, each at the lowest offset that is free during its passes.
    CHECK(f.offset(0) == 0);
    CHECK(f.offset(2) == 0);
    CHECK(f.device.place(f.buffers[0]).offset == 4096);
    CHECK(f.offset(1) == kSize);
    CHECK(f.device.memory_sizes() == std::vector{kSize + 512});

    REQUIRE(frame.barrier_batches.size() == 6);
    CHECK(frame.barrier_batches[1].memory.empty());
    CHECK(frame.barrier_batches[2].memory == Memory{{State::ShaderReadOnly, State::ComputeWrite}});
    CHECK(frame.barrier_batches[2].buffers.empty());
    // Each layer is first used in its own pass, and each waits.
    for (const std::size_t layer : {std::size_t{0}, std::size_t{1}}) {
        const auto& batch = frame.barrier_batches[3 + layer];
        CHECK(batch.memory == Memory{{State::ShaderReadOnly, State::DepthAttachmentWrite}});
        REQUIRE(batch.images.size() == 1);
        CHECK(batch.images[0].image == f.images[2]);
        CHECK(batch.images[0].range.base_layer == layer);
        CHECK(batch.images[0].discard);
    }

    // The first resource of the next frame waits for everything that used its memory.
    const auto& next = f.run(build);
    CHECK(next.barrier_batches[0].memory ==
          Memory{{State::ShaderReadOnly, State::ColorAttachmentWrite},
                 {State::IndirectArgumentRead, State::ColorAttachmentWrite}});
    f.run(build);
    CHECK(f.device.last_frame().barrier_batches[0].memory.size() == 2); // none pile up
}

TEST_CASE("a layer no pass used keeps the wait for the resource before it", "[render_graph]") {
    Frame f;
    const auto& frame = f.run([](RenderGraph& graph) {
        const GraphImageHandle first = graph.create_image("first", kColor);
        TransientImageDesc layered{
            .width = 64, .height = 32, .format = rhi::Format::D32_SFLOAT, .array_layers = 2};
        const GraphImageHandle half_used = graph.create_image("half used", layered);
        const GraphImageHandle last =
            graph.create_image("last", {.width = 128, .height = 32, .format = kColor.format});
        graph.add_pass({.name = "first", .color = {{.image = first}}, .never_cull = true});
        graph.add_pass(
            {.name = "half", .depth = {{.image = half_used, .layer = 1}}, .never_cull = true});
        graph.add_pass({.name = "last", .color = {{.image = last}}, .never_cull = true});
    });
    REQUIRE(frame.barrier_batches.size() == 3);
    CHECK(frame.barrier_batches[2].memory ==
          Memory{{State::ColorAttachmentWrite, State::ColorAttachmentWrite},
                 {State::DepthAttachmentWrite, State::ColorAttachmentWrite}});
}

TEST_CASE("resources with different memory types get blocks of their own", "[render_graph]") {
    Frame f;
    f.device.depth_memory_types = 2;
    f.run([](RenderGraph& graph) {
        TransientImageDesc depth = kColor;
        depth.format = rhi::Format::D32_SFLOAT;
        graph.add_pass({.name = "color",
                        .color = {{.image = graph.create_image("color", kColor)}},
                        .never_cull = true});
        graph.add_pass({.name = "depth",
                        .depth = {{.image = graph.create_image("depth", depth)}},
                        .never_cull = true});
    });
    CHECK(f.device.memory_sizes() == std::vector{kSize, kSize});
}

TEST_CASE("the pooled mode shares nothing and the clobbered mode fills each place",
          "[render_graph]") {
    Frame pooled(TransientMode::Pooled);
    const auto& apart = pooled.chain();
    CHECK(pooled.device.memory_sizes().empty());
    CHECK(pooled.device.live_images() == 4);
    for (const auto& batch : apart.barrier_batches) {
        CHECK(batch.memory.empty());
    }
    CHECK(apart.fills.empty());
    pooled.pool.begin_frame();
    CHECK(pooled.pool.last_frame_memory().requested_bytes == 4 * kSize);
    CHECK(pooled.pool.last_frame_memory().allocated_bytes == 4 * kSize);

    Frame clobbered(TransientMode::Clobbered);
    const auto& filled = clobbered.chain();
    REQUIRE(filled.fills.size() == 4);
    for (std::size_t i = 0; i < 4; ++i) {
        const auto& [range, value] = filled.fills[i];
        CHECK(range.offset == clobbered.offset(i));
        CHECK(range.size == kSize);
        CHECK(value == 0xFFFFFFFF);
    }
    // The fill waits for the last use, and the first use for the fill.
    CHECK(filled.barrier_batches[0].memory ==
          Memory{{State::TransferDst, State::ColorAttachmentWrite}});
    const auto waits = std::ranges::count_if(filled.barrier_batches, [](const auto& batch) {
        return batch.memory == Memory{{State::ShaderReadOnly, State::TransferDst}};
    });
    CHECK(waits == 2); // the third and the fourth link

    CHECK(parse_transient_mode("clobbered") == TransientMode::Clobbered);
    CHECK_FALSE(parse_transient_mode("off"));
    CHECK(transient_mode_name(TransientMode::Pooled) == "pooled");
}

TEST_CASE("shared memory follows the size the frames need", "[render_graph]") {
    Frame f;
    f.chain(64);
    f.chain(128);
    for (std::uint32_t i = 0; i <= TransientPool::kRetainedFrames; ++i) {
        f.chain(128);
    }
    CHECK(f.device.memory_sizes() == std::vector{4 * kSize}); // the small block is gone
    for (std::uint32_t i = 0; i <= TransientPool::kRetainedFrames + 1; ++i) {
        f.chain(64);
    }
    CHECK(f.device.memory_sizes() == std::vector{2 * kSize});
    CHECK(f.device.live_images() == 3); // the last link is not sampled, so it is another image
    CHECK(f.device.invalid_destroys() == 0);
}

TEST_CASE("a frame that fails to record leaves the shared memory as it was", "[render_graph]") {
    Frame f;
    const auto clear = [&](bool fail) {
        return f
            .run([fail](RenderGraph& graph) {
                graph.add_pass({.name = "clear",
                                .kind = PassKind::Compute,
                                .buffers = {{.buffer = graph.create_buffer("list", {.size = 64}),
                                             .usage = Usage::ComputeWrite}},
                                .never_cull = true,
                                .execute = [fail](rhi::CommandList&) {
                                    if (fail) {
                                        throw std::runtime_error("injected");
                                    }
                                }});
            })
            .barrier_batches;
    };
    CHECK_THROWS_AS(clear(true), std::runtime_error);
    CHECK(clear(false).empty()); // nothing ran before it
    CHECK_THROWS_AS(clear(true), std::runtime_error);
    const auto batches = clear(false);
    REQUIRE(batches.size() == 1);
    CHECK(batches[0].memory.empty()); // the same buffer in the same place
    REQUIRE(batches[0].buffers.size() == 1);
    CHECK(batches[0].buffers[0].before == State::ComputeWrite);
    CHECK(f.device.memory_sizes().size() == 1);
}

TEST_CASE("an exported resource has memory of its own", "[render_graph]") {
    Frame f;
    rhi::ImageHandle kept;
    f.run([&](RenderGraph& graph) {
        const GraphImageHandle image = graph.create_image("kept", kColor);
        graph.export_image(image, State::ShaderReadOnly);
        graph.add_pass({.name = "draw",
                        .color = {{.image = image}},
                        .execute = [&, image](rhi::CommandList&) { kept = graph.image(image); }});
    });
    CHECK(f.device.memory_sizes().empty());
    f.pool.begin_frame();
    CHECK(f.pool.last_frame_memory().allocated_bytes == 0); // the caller owns it now
    f.device.destroy_image(kept);
    CHECK(f.device.live_images() == 0);
    CHECK(f.device.invalid_destroys() == 0);
}
