#include <aurore/render_graph/graph.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "counting_device.hpp"

using namespace aurore;
using namespace aurore::render_graph;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::MessageMatches;
using State = rhi::ResourceState;
using Event = test::CountingDevice::FrameEvent;

namespace {

constexpr TransientImageDesc kColor{
    .width = 64, .height = 32, .format = rhi::Format::R16G16B16A16_SFLOAT};
constexpr TransientImageDesc kDepth{.width = 64, .height = 32, .format = rhi::Format::D32_SFLOAT};

// A device with frames enabled, its pool and an image and a buffer to import.
struct Fixture {
    test::CountingDevice device;
    TransientPool pool{device};
    rhi::ImageHandle image = device.create_image({.width = 64,
                                                  .height = 32,
                                                  .format = rhi::Format::R8G8B8A8_SRGB,
                                                  .usage = rhi::ImageUsage::ColorAttachment});
    rhi::BufferHandle buffer =
        device.create_buffer({.size = 16, .usage = rhi::BufferUsage::StorageBuffer});

    Fixture() {
        device.enable_frames(true);
    }
    const test::CountingDevice::FrameCommandList& run(RenderGraph& graph) {
        graph.compile();
        device.render_frame([&](rhi::CommandList& cmd) { graph.execute(cmd); });
        return device.last_frame();
    }
};

std::vector<std::string> names(const RenderGraph& graph) {
    std::vector<std::string> result;
    for (const CompiledPass& pass : graph.compiled_passes()) {
        result.push_back(pass.name);
    }
    return result;
}

PassDesc compute(std::string name, std::vector<ImageAccess> images,
                 std::vector<BufferAccess> buffers = {}) {
    return {.name = std::move(name),
            .kind = PassKind::Compute,
            .images = std::move(images),
            .buffers = std::move(buffers)};
}

auto graph_error(const std::string& text) {
    return MessageMatches(ContainsSubstring(text));
}

} // namespace

TEST_CASE("a graph of transients derives targets, barriers and store operations",
          "[render_graph]") {
    Fixture f;
    RenderGraph graph(f.pool);
    const GraphImageHandle hdr = graph.create_image("hdr", kColor);
    const GraphImageHandle depth = graph.create_image("depth", kDepth);
    const GraphImageHandle output =
        graph.import_image("output", {.image = f.image, .initial_state = State::ShaderReadOnly});
    rhi::ImageHandle bound;

    graph.add_pass({.name = "scene",
                    .color = {{.image = hdr, .clear = {1.0F, 2.0F, 3.0F, 0.0F}}},
                    .depth = {{.image = depth, .clear = 0.0F}},
                    .execute = [](rhi::CommandList& cmd) { cmd.draw(3); }});
    graph.add_pass({.name = "post",
                    .color = {{.image = output, .load = rhi::LoadOp::Discard}},
                    .images = {{.image = hdr}},
                    .execute = [&](rhi::CommandList& cmd) {
                        bound = graph.image(hdr);
                        cmd.draw(3);
                    }});
    const auto& frame = f.run(graph);

    REQUIRE(names(graph) == std::vector<std::string>{"scene", "post"});
    // The graph begins and ends the rendering around each callback, inside the pass's label.
    CHECK(frame.events == std::vector{Event::Transition, Event::BeginOffscreen, Event::Draw,
                                      Event::EndRendering, Event::Transition, Event::BeginOffscreen,
                                      Event::Draw, Event::EndRendering, Event::Transition});
    REQUIRE(frame.timings.size() == 2);
    CHECK(frame.timings[0].name == "scene");
    CHECK(frame.timings[1].name == "post");
    CHECK(frame.labels_ended == 2);

    REQUIRE(frame.offscreen_renderings.size() == 2);
    const rhi::OffscreenRenderingDesc& scene = frame.offscreen_renderings[0];
    CHECK(scene.color_image == bound);
    CHECK(scene.clear_color == std::array{1.0F, 2.0F, 3.0F, 0.0F});
    CHECK(scene.clear_depth == 0.0F);
    // The colour is read later, the depth is not.
    CHECK(scene.color_ops ==
          rhi::AttachmentOps{.load = rhi::LoadOp::Clear, .store = rhi::StoreOp::Store});
    CHECK(scene.depth_ops ==
          rhi::AttachmentOps{.load = rhi::LoadOp::Clear, .store = rhi::StoreOp::Discard});
    CHECK(frame.offscreen_renderings[1].color_image == f.image);
    CHECK(frame.offscreen_renderings[1].color_ops ==
          rhi::AttachmentOps{.load = rhi::LoadOp::Discard, .store = rhi::StoreOp::Store});

    // One batch before each pass and one for the final state.
    REQUIRE(frame.barrier_batches.size() == 3);
    const auto& first = frame.barrier_batches[0].images;
    REQUIRE(first.size() == 2);
    CHECK(first[0].after == State::ColorAttachmentWrite);
    CHECK(first[1].after == State::DepthAttachmentWrite);
    CHECK((first[0].discard && first[1].discard));
    const auto& second = frame.barrier_batches[1].images;
    REQUIRE(second.size() == 2);
    CHECK(second[0].image == f.image);
    CHECK(second[0].before == State::ShaderReadOnly);
    CHECK(second[0].discard); // LoadOp::Discard
    CHECK(second[1].image == bound);
    CHECK(second[1].before == State::ColorAttachmentWrite);
    CHECK(second[1].after == State::ShaderReadOnly);
    CHECK_FALSE(second[1].discard);
    const auto& last = frame.barrier_batches[2].images;
    REQUIRE(last.size() == 1);
    CHECK(last[0].image == f.image);
    CHECK(last[0].after == State::ShaderReadOnly);

    // The device usage comes from the passes.
    const rhi::ImageDesc* desc = f.device.image_desc(bound);
    REQUIRE(desc != nullptr);
    CHECK(desc->usage == (rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled));
}

TEST_CASE("a transient is reused by later graphs and destroyed when unused", "[render_graph]") {
    Fixture f;
    const std::size_t imported = f.device.images_created();
    const auto frame = [&](std::uint32_t width, bool fail = false) {
        TransientImageDesc desc = kColor;
        desc.width = width;
        RenderGraph graph(f.pool);
        const GraphImageHandle image = graph.create_image("image", desc);
        graph.add_pass({.name = "draw",
                        .color = {{.image = image}},
                        .never_cull = true,
                        .execute = [fail](rhi::CommandList&) {
                            if (fail) {
                                throw std::runtime_error("injected");
                            }
                        }});
        f.run(graph);
        return f.device.last_frame().barrier_batches.at(0).images.at(0);
    };

    CHECK(frame(64).before == State::Undefined);
    // Two graphs of one frame and the next frames share it; each use waits for the last one.
    const rhi::ImageBarrier again = frame(64);
    CHECK(again.before == State::ColorAttachmentWrite);
    CHECK(again.discard);
    CHECK(f.device.images_created() == imported + 1);
    // A frame that fails to record gives the image back.
    CHECK_THROWS_AS(frame(64, true), std::runtime_error);
    CHECK(frame(64).image == again.image);
    CHECK(f.device.images_created() == imported + 1);

    frame(128); // a resize
    CHECK(f.device.live_images() == imported + 2);
    for (std::uint32_t i = 0; i <= TransientPool::kRetainedFrames; ++i) {
        f.pool.begin_frame();
        frame(128);
    }
    CHECK(f.device.live_images() == imported + 1);
    CHECK(f.device.image_desc(again.image) == nullptr);
}

TEST_CASE("the pool frees what it holds", "[render_graph]") {
    test::CountingDevice device;
    {
        TransientPool pool(device);
        pool.release(pool.acquire(rhi::BufferDesc{.size = 4}));
        pool.release(pool.acquire(rhi::ImageDesc{.width = 1, .height = 1}));
        CHECK(device.live_buffers() == 1);
        CHECK(device.live_images() == 1);
    }
    CHECK(device.live_buffers() == 0);
    CHECK(device.live_images() == 0);
    CHECK(device.invalid_destroys() == 0);

    test::NullDevice broken; // creates nothing
    TransientPool pool(broken);
    CHECK_THROWS_AS(pool.acquire(rhi::ImageDesc{}), std::runtime_error);
    CHECK_THROWS_AS(pool.acquire(rhi::BufferDesc{}), std::runtime_error);
}

TEST_CASE("buffers get barriers for every write, not between equal reads", "[render_graph]") {
    Fixture f;
    RenderGraph graph(f.pool);
    const GraphBufferHandle arguments = graph.create_buffer("arguments", {.size = 64});
    const GraphBufferHandle stream =
        graph.import_buffer("stream", {.buffer = f.buffer,
                                       .initial_state = State::VertexBufferRead,
                                       .final_state = State::VertexBufferRead});
    const GraphImageHandle color = graph.import_swapchain_image();

    graph.add_pass(compute("clear", {}, {{.buffer = arguments, .usage = Usage::ComputeWrite}}));
    graph.add_pass(compute("cull", {},
                           {{.buffer = arguments, .usage = Usage::ComputeReadWrite},
                            {.buffer = stream, .usage = Usage::ComputeWrite}}));
    graph.add_pass(
        compute("compact", {}, {{.buffer = arguments, .usage = Usage::ComputeReadWrite}}));
    for (const char* name : {"draw", "overlay"}) {
        graph.add_pass({.name = name,
                        .color = {{.image = color,
                                   .load = std::string(name) == "draw" ? rhi::LoadOp::Clear
                                                                       : rhi::LoadOp::Load}},
                        .buffers = {{.buffer = arguments, .usage = Usage::IndirectArgument},
                                    {.buffer = stream, .usage = Usage::VertexBuffer}}});
    }
    const auto& frame = f.run(graph);

    REQUIRE(names(graph) ==
            std::vector<std::string>{"clear", "cull", "compact", "draw", "overlay"});
    const auto& passes = graph.compiled_passes();
    CHECK(passes[0].barriers.buffers.empty()); // a new buffer has nothing to wait for
    REQUIRE(passes[1].barriers.buffers.size() == 2);
    CHECK(passes[1].barriers.buffers[0].before == State::ComputeWrite);
    CHECK(passes[1].barriers.buffers[0].after == State::ComputeReadWrite);
    CHECK(passes[1].barriers.buffers[1].before == State::VertexBufferRead);
    // The same state, but a write to wait for.
    REQUIRE(passes[2].barriers.buffers.size() == 1);
    CHECK(passes[2].barriers.buffers[0].before == State::ComputeReadWrite);
    CHECK(passes[2].barriers.buffers[0].after == State::ComputeReadWrite);
    REQUIRE(passes[3].barriers.buffers.size() == 2);
    CHECK(passes[3].barriers.buffers[0].after == State::IndirectArgumentRead);
    CHECK(passes[3].barriers.buffers[1].after == State::VertexBufferRead);
    CHECK(passes[4].barriers.buffers.empty());
    CHECK(graph.final_barriers().buffers.empty());

    CHECK(f.device.usage(graph.buffer(arguments)) ==
          (rhi::BufferUsage::StorageBuffer | rhi::BufferUsage::IndirectBuffer));

    // The device's own transition covers the swapchain image's first use only.
    CHECK(passes[3].barriers.images.empty());
    REQUIRE(passes[4].barriers.images.size() == 1);
    CHECK(passes[4].barriers.images[0].before == State::ColorAttachmentWrite);
    CHECK_FALSE(passes[4].barriers.images[0].discard);
    CHECK(graph.final_barriers().images.empty());
    REQUIRE(frame.swapchain_renderings.size() == 2);
    CHECK(frame.swapchain_renderings[0].load == rhi::LoadOp::Clear);
    CHECK(frame.swapchain_renderings[0].store == rhi::StoreOp::Store);
    CHECK(frame.swapchain_renderings[1].load == rhi::LoadOp::Load);
}

TEST_CASE("one pass reads a buffer in several ways", "[render_graph]") {
    Fixture f;
    using Changes = std::vector<std::pair<State, State>>;
    const auto changes = [](const std::vector<CompiledBufferBarrier>& barriers) {
        Changes result;
        for (const CompiledBufferBarrier& barrier : barriers) {
            result.emplace_back(barrier.before, barrier.after);
        }
        return result;
    };
    const auto draw = [&](RenderGraph& graph, std::vector<BufferAccess> buffers) {
        graph.add_pass({.name = "draw",
                        .color = {{.image = graph.create_image("color", kColor)}},
                        .buffers = std::move(buffers),
                        .never_cull = true});
    };

    SECTION("an imported one") {
        RenderGraph graph(f.pool);
        const GraphBufferHandle buffer =
            graph.import_buffer("generated", {.buffer = f.buffer,
                                              .initial_state = State::VertexBufferRead,
                                              .final_state = State::VertexBufferRead});
        const BufferAccess arguments{.buffer = buffer, .usage = Usage::IndirectArgument};
        const BufferAccess stream{.buffer = buffer, .usage = Usage::VertexBuffer};
        const BufferAccess write{.buffer = buffer, .usage = Usage::ComputeWrite};
        graph.add_pass(compute("generate", {}, {write}));
        draw(graph, {arguments, stream, stream});
        draw(graph, {stream});
        graph.add_pass(compute("again", {}, {write}));
        draw(graph, {arguments});
        draw(graph, {arguments, stream});
        graph.compile();

        std::vector<Changes> placed;
        for (const CompiledPass& pass : graph.compiled_passes()) {
            placed.push_back(changes(pass.barriers.buffers));
        }
        CHECK(placed ==
              std::vector<Changes>{{{State::VertexBufferRead, State::ComputeWrite}},
                                   {{State::ComputeWrite, State::IndirectArgumentRead},
                                    {State::ComputeWrite, State::VertexBufferRead}},
                                   {}, // the write is already visible to it
                                   // Both reads of the first draw, not only the last pass's.
                                   {{State::IndirectArgumentRead, State::ComputeWrite},
                                    {State::VertexBufferRead, State::ComputeWrite}},
                                   {{State::ComputeWrite, State::IndirectArgumentRead}},
                                   {{State::IndirectArgumentRead, State::VertexBufferRead}}});
        // The next graph waits for the final state, which the other reads therefore join.
        CHECK(changes(graph.final_barriers().buffers) ==
              Changes{{State::IndirectArgumentRead, State::VertexBufferRead}});
    }

    SECTION("a transient that the next graph reuses") {
        for (const bool reused : {false, true}) {
            RenderGraph graph(f.pool);
            const GraphBufferHandle buffer = graph.create_buffer("generated", {.size = 64});
            graph.add_pass(
                compute("generate", {}, {{.buffer = buffer, .usage = Usage::ComputeWrite}}));
            draw(graph, {{.buffer = buffer, .usage = Usage::IndirectArgument},
                         {.buffer = buffer, .usage = Usage::VertexBuffer}});
            f.run(graph);
            CHECK(changes(graph.compiled_passes()[0].barriers.buffers) ==
                  (reused ? Changes{{State::IndirectArgumentRead, State::ComputeWrite},
                                    {State::VertexBufferRead, State::ComputeWrite}}
                          : Changes{}));
        }
    }

    SECTION("but not while it writes it") {
        RenderGraph graph(f.pool);
        const GraphBufferHandle buffer = graph.import_buffer("generated", {.buffer = f.buffer});
        graph.add_pass(compute("both", {},
                               {{.buffer = buffer, .usage = Usage::ComputeWrite},
                                {.buffer = buffer, .usage = Usage::ComputeRead}}));
        CHECK_THROWS_MATCHES(graph.compile(), std::logic_error, graph_error("conflicting"));
    }
}

TEST_CASE("layers and mip levels are tracked apart", "[render_graph]") {
    Fixture f;
    SECTION("shadow cascades write one layer each, then the array is read") {
        RenderGraph graph(f.pool);
        TransientImageDesc desc = kDepth;
        desc.array_layers = 4;
        const GraphImageHandle shadow_map = graph.create_image("shadow_map", desc);
        for (std::uint32_t layer = 0; layer < 4; ++layer) {
            graph.add_pass({.name = "cascade_" + std::to_string(layer),
                            .depth = {{.image = shadow_map, .layer = layer}}});
        }
        graph.add_pass({.name = "scene",
                        .color = {{.image = graph.import_swapchain_image()}},
                        .images = {{.image = shadow_map}}});
        const auto& frame = f.run(graph);
        const auto& passes = graph.compiled_passes();
        REQUIRE(passes.size() == 5);
        for (std::uint32_t layer = 0; layer < 4; ++layer) {
            REQUIRE(passes[layer].barriers.images.size() == 1);
            CHECK(passes[layer].barriers.images[0].range ==
                  rhi::ImageSubresourceRange{.base_layer = layer});
            CHECK(passes[layer].depth.store == rhi::StoreOp::Store);
            CHECK(frame.offscreen_renderings[layer].depth_layer == layer);
            CHECK_FALSE(frame.offscreen_renderings[layer].color_image.valid());
        }
        REQUIRE(passes[4].barriers.images.size() == 1);
        CHECK(passes[4].barriers.images[0].range == rhi::ImageSubresourceRange{.layer_count = 4});
    }
    SECTION("a mip chain reads one level while it writes the next") {
        RenderGraph graph(f.pool);
        const GraphImageHandle chain =
            graph.import_image("chain", {.image = f.image, .mip_levels = 3, .array_layers = 6});
        graph.add_pass(compute(
            "mip_0",
            {{.image = chain, .usage = Usage::ComputeWrite, .range = {{.layer_count = 6}}}}));
        for (std::uint32_t mip = 1; mip < 3; ++mip) {
            graph.add_pass(compute("mip_" + std::to_string(mip),
                                   {{.image = chain,
                                     .usage = Usage::ComputeRead,
                                     .range = {{.base_mip = mip - 1, .layer_count = 6}}},
                                    {.image = chain,
                                     .usage = Usage::ComputeWrite,
                                     .range = {{.base_mip = mip, .layer_count = 6}}}}));
        }
        graph.compile();
        const auto& passes = graph.compiled_passes();
        REQUIRE(passes.size() == 3);
        // The first pass moves every level for its first use.
        REQUIRE(passes[0].barriers.images.size() == 1);
        CHECK(passes[0].barriers.images[0].before == State::Undefined);
        CHECK(passes[0].barriers.images[0].range ==
              rhi::ImageSubresourceRange{.mip_count = 3, .layer_count = 6});
        REQUIRE(passes[1].barriers.images.size() == 1);
        CHECK(passes[1].barriers.images[0].before == State::ComputeWrite);
        CHECK(passes[1].barriers.images[0].after == State::ComputeShaderReadOnly);
        // The read levels leave together, the written one apart.
        const auto& last = graph.final_barriers().images;
        REQUIRE(last.size() == 2);
        CHECK(last[0].before == State::ComputeShaderReadOnly);
        CHECK(last[0].range == rhi::ImageSubresourceRange{.mip_count = 2, .layer_count = 6});
        CHECK(last[1].before == State::ComputeWrite);
        CHECK(last[1].range == rhi::ImageSubresourceRange{.base_mip = 2, .layer_count = 6});
    }
}

TEST_CASE("passes whose results nothing uses are dropped", "[render_graph]") {
    Fixture f;
    RenderGraph graph(f.pool);
    const GraphImageHandle output = graph.import_image("output", {.image = f.image});
    const GraphImageHandle unused = graph.create_image("unused", kColor);
    const GraphImageHandle source = graph.create_image("source", kColor);
    const GraphImageHandle debug = graph.create_image("debug", kColor);

    graph.add_pass({.name = "source", .color = {{.image = source}}});
    graph.add_pass(
        {.name = "feeds_unused", .color = {{.image = unused}}, .images = {{.image = source}}});
    graph.add_pass({.name = "overwritten", .color = {{.image = output}}});
    graph.add_pass({.name = "output", .color = {{.image = output}}});
    graph.add_pass({.name = "overlay", .color = {{.image = output, .load = rhi::LoadOp::Load}}});
    graph.add_pass({.name = "debug", .color = {{.image = debug}}, .never_cull = true});
    graph.compile();

    CHECK(names(graph) == std::vector<std::string>{"output", "overlay", "debug"});
    CHECK(graph.compiled_passes()[0].color.store == rhi::StoreOp::Store);
    CHECK(graph.compiled_passes()[2].color.store == rhi::StoreOp::Discard);
    // Only what a kept pass uses exists.
    CHECK(graph.image(debug).valid());
    CHECK_THROWS_MATCHES(graph.image(unused), std::logic_error, graph_error("'unused'"));
    CHECK_THROWS_MATCHES(graph.image(source), std::logic_error, graph_error("'source'"));
}

TEST_CASE("the layers that successive passes fill move in one batch", "[render_graph]") {
    Fixture f;
    RenderGraph graph(f.pool);
    const GraphImageHandle cascades = graph.import_image(
        "cascades", {.image = f.image, .initial_state = State::ShaderReadOnly, .array_layers = 3});
    for (std::uint32_t layer = 0; layer < 3; ++layer) {
        graph.add_pass({.name = "cascade", .depth = {{.image = cascades, .layer = layer}}});
    }
    graph.add_pass(
        {.name = "again", .depth = {{.image = cascades, .load = rhi::LoadOp::Load, .layer = 1}}});
    graph.compile();

    const auto& passes = graph.compiled_passes();
    REQUIRE(passes.size() == 4);
    REQUIRE(passes[0].barriers.images.size() == 1);
    CHECK(passes[0].barriers.images[0].before == State::ShaderReadOnly);
    CHECK(passes[0].barriers.images[0].range.base_layer == 0);
    CHECK(passes[0].barriers.images[0].range.layer_count == 3);
    CHECK(passes[1].barriers.images.empty());
    CHECK(passes[2].barriers.images.empty());
    // A second use waits for the first one, right before its pass.
    REQUIRE(passes[3].barriers.images.size() == 1);
    CHECK(passes[3].barriers.images[0].before == State::DepthAttachmentWrite);
    CHECK(passes[3].barriers.images[0].range.base_layer == 1);
}

TEST_CASE("imports and exports end in their declared state", "[render_graph]") {
    Fixture f;
    rhi::ImageHandle exported;
    rhi::BufferHandle exported_buffer;
    {
        RenderGraph graph(f.pool);
        const GraphImageHandle history =
            graph.import_image("history", {.image = f.image,
                                           .initial_state = State::ColorAttachmentWrite,
                                           .final_state = State::ColorAttachmentWrite});
        const GraphImageHandle result = graph.create_image("result", kColor);
        const GraphBufferHandle counters = graph.create_buffer("counters", {.size = 8});
        graph.export_image(result, State::ShaderReadOnly);
        graph.export_buffer(counters, State::TransferSrc);
        graph.add_pass(compute("fill", {{.image = result, .usage = Usage::ComputeWrite}},
                               {{.buffer = counters, .usage = Usage::ComputeWrite}}));
        f.run(graph);

        CHECK(history.valid());
        // Untouched and already in its final state: no transition.
        REQUIRE(graph.final_barriers().images.size() == 1);
        CHECK(graph.final_barriers().images[0].image == result);
        CHECK(graph.final_barriers().images[0].after == State::ShaderReadOnly);
        REQUIRE(graph.final_barriers().buffers.size() == 1);
        CHECK(graph.final_barriers().buffers[0].after == State::TransferSrc);
        exported = graph.image(result);
        exported_buffer = graph.buffer(counters);
    }
    // The caller owns them now: the pool makes new ones.
    CHECK(f.pool
              .acquire(rhi::ImageDesc{.width = 64,
                                      .height = 32,
                                      .format = kColor.format,
                                      .usage = rhi::ImageUsage::Storage})
              .handle != exported);
    CHECK(f.pool.acquire(rhi::BufferDesc{.size = 8, .usage = rhi::BufferUsage::StorageBuffer})
              .handle != exported_buffer);

    RenderGraph unwritten(f.pool);
    unwritten.export_image(unwritten.create_image("never", kColor), State::ShaderReadOnly);
    CHECK_THROWS_MATCHES(unwritten.compile(), std::logic_error, graph_error("'never'"));
}

TEST_CASE("passes run in declaration order except a read of something not yet written",
          "[render_graph]") {
    Fixture f;
    RenderGraph graph(f.pool);
    const GraphImageHandle output = graph.import_image("output", {.image = f.image});
    const GraphImageHandle ping = graph.create_image("ping", kColor);
    const GraphImageHandle pong = graph.create_image("pong", kColor);
    const auto draw = [&](const char* name, GraphImageHandle to, GraphImageHandle from) {
        graph.add_pass({.name = name, .color = {{.image = to}}, .images = {{.image = from}}});
    };
    SECTION("a late writer") {
        draw("reader", output, ping);
        graph.add_pass({.name = "writer", .color = {{.image = ping}}});
        graph.compile();
        CHECK(names(graph) == std::vector<std::string>{"writer", "reader"});
    }
    SECTION("a ping-pong chain reads each generation") {
        graph.add_pass({.name = "start", .color = {{.image = ping}}});
        draw("blur_x", pong, ping);
        draw("blur_y", ping, pong);
        draw("finish", output, ping);
        graph.compile();
        CHECK(names(graph) == std::vector<std::string>{"start", "blur_x", "blur_y", "finish"});
        CHECK(graph.compiled_passes()[2].barriers.images.size() == 2);
    }
    SECTION("a cycle is refused") {
        draw("a", ping, pong);
        draw("b", pong, ping);
        draw("after", output, ping);
        CHECK_THROWS_MATCHES(graph.compile(), std::logic_error,
                             graph_error("cycle blocks the passes 'a', 'b'"));
    }
}

TEST_CASE("the graph refuses misuse", "[render_graph]") {
    Fixture f;
    RenderGraph graph(f.pool);
    const GraphImageHandle image = graph.import_image("image", {.image = f.image});
    const GraphBufferHandle buffer = graph.create_buffer("buffer", {.size = 4});
    const auto refuses = [&](PassDesc pass, const char* text) {
        graph.add_pass(std::move(pass));
        CHECK_THROWS_MATCHES(graph.compile(), std::logic_error, graph_error(text));
    };
    SECTION("contents nobody wrote") {
        refuses({.name = "load", .color = {{.image = image, .load = rhi::LoadOp::Load}}},
                "pass 'load' reads 'image'");
    }
    SECTION("two uses of one subresource") {
        refuses(compute("both", {{.image = image, .usage = Usage::ComputeRead},
                                 {.image = image, .usage = Usage::ComputeWrite}}),
                "conflicting");
    }
    SECTION("a range outside the image") {
        refuses(
            compute("range",
                    {{.image = image, .usage = Usage::ComputeWrite, .range = {{.base_layer = 1}}}}),
            "outside");
    }
    SECTION("a usage of another pass kind") {
        refuses(compute("sample", {{.image = image}}), "does not allow");
    }
    SECTION("a usage of another resource") {
        refuses({.name = "stream",
                 .color = {{.image = graph.create_image("target", kColor)}},
                 .images = {{.image = image, .usage = Usage::VertexBuffer}}},
                "does not allow");
    }
    SECTION("targets outside a raster pass") {
        refuses({.name = "targets", .kind = PassKind::Compute, .color = {{.image = image}}},
                "targets");
        CHECK_THROWS_AS(graph.compile(), std::logic_error);
    }
    SECTION("a raster pass without targets") {
        refuses({.name = "none"}, "targets");
    }
    SECTION("a foreign handle") {
        refuses(compute("foreign", {{.image = {.id = buffer.id}, .usage = Usage::ComputeWrite}}),
                "does not belong");
    }
    SECTION("an invalid import, and work after compile") {
        CHECK_THROWS_AS(graph.import_image("none", {}), std::logic_error);
        CHECK_THROWS_AS(graph.create_image("empty", {}), std::logic_error);
        graph.compile();
        CHECK_THROWS_AS(graph.compile(), std::logic_error);
        CHECK_THROWS_AS(graph.add_pass({}), std::logic_error);
        CHECK_THROWS_AS(graph.create_buffer("late", {.size = 4}), std::logic_error);
        test::FakeCommandListBase cmd;
        graph.execute(cmd);
        CHECK_THROWS_AS(graph.execute(cmd), std::logic_error);
    }
}
