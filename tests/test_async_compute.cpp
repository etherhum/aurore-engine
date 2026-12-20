// Async compute in the render graph (0045:T005b): which passes leave the graphics queue, what each
// queue waits for, and the fallbacks.

#include <aurore/render_graph/graph.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "counting_device.hpp"

using namespace aurore;
using namespace aurore::render_graph;
using State = rhi::ResourceState;
using Log = std::vector<std::string>;

namespace {

constexpr TransientImageDesc kColor{
    .width = 64, .height = 32, .format = rhi::Format::R16G16B16A16_SFLOAT};

struct Frame {
    test::CountingDevice device;
    bool allowed = true;

    explicit Frame(bool supported = true) {
        device.limits.async_compute = supported;
        device.enable_frames(true);
    }
    Log run(const std::vector<std::function<void(RenderGraph&)>>& graphs) {
        TransientPool pool(device, TransientMode::Aliased, allowed);
        device.render_frame([&](rhi::CommandList& cmd) {
            for (const auto& build : graphs) {
                RenderGraph graph(pool);
                build(graph);
                graph.compile();
                graph.execute(cmd);
            }
        });
        return device.queue_log();
    }
};

PassDesc compute(std::string name, PassKind kind, std::vector<BufferAccess> buffers,
                 std::vector<ImageAccess> images = {}) {
    return {.name = std::move(name),
            .kind = kind,
            .images = std::move(images),
            .buffers = std::move(buffers),
            .never_cull = true};
}

// A raster pass with a target of its own.
PassDesc draw(RenderGraph& graph, std::string name, std::vector<BufferAccess> buffers = {}) {
    return {.name = std::move(name),
            .color = {{.image = graph.create_image("target", kColor)}},
            .buffers = std::move(buffers),
            .never_cull = true};
}

// The lights are culled beside the shadows; the scene reads the result.
void independent(RenderGraph& graph) {
    const GraphBufferHandle lights = graph.create_buffer("lights", {.size = 64});
    graph.add_pass(draw(graph, "shadows"));
    graph.add_pass(compute("cull", PassKind::AsyncCompute,
                           {{.buffer = lights, .usage = Usage::ComputeWrite}}));
    graph.add_pass(draw(graph, "more shadows"));
    graph.add_pass(draw(graph, "scene", {{.buffer = lights, .usage = Usage::FragmentRead}}));
}

} // namespace

TEST_CASE("an async pass runs beside the graphics work it shares nothing with",
          "[render_graph][async_compute]") {
    Frame f;
    CHECK(f.run({independent}) == Log{"graphics runs shadows", "async runs cull", "async signals 1",
                                      "graphics runs more shadows", "graphics waits for 1",
                                      "graphics runs scene"});
    // Each queue records its own barriers.
    CHECK(f.device.last_async_frame().barrier_batches.empty()); // a new buffer waits for nothing
    const auto& batches = f.device.last_frame().barrier_batches;
    REQUIRE_FALSE(batches.empty());
    REQUIRE(batches.back().buffers.size() == 1);
    CHECK(batches.back().buffers[0].before == State::ComputeWrite);
    CHECK(batches.back().buffers[0].after == State::ShaderReadOnly);
}

TEST_CASE("an async pass waits for its last graphics producer only",
          "[render_graph][async_compute]") {
    Frame f;
    const auto build = [](RenderGraph& graph) {
        const GraphBufferHandle input = graph.create_buffer("input", {.size = 64});
        const GraphBufferHandle output = graph.create_buffer("output", {.size = 64});
        graph.add_pass(compute("produce", PassKind::Compute,
                               {{.buffer = input, .usage = Usage::ComputeWrite}}));
        graph.add_pass(draw(graph, "unrelated"));
        graph.add_pass(compute("first", PassKind::AsyncCompute,
                               {{.buffer = input, .usage = Usage::ComputeRead},
                                {.buffer = output, .usage = Usage::ComputeWrite}}));
        // Both queues read it now: the first read may have moved it, so they are ordered too.
        graph.add_pass(draw(graph, "reader", {{.buffer = input, .usage = Usage::FragmentRead}}));
        graph.add_pass(compute("second", PassKind::AsyncCompute,
                               {{.buffer = output, .usage = Usage::ComputeReadWrite}}));
    };
    // What the graph leaves is ready for whatever the graphics queue does next.
    CHECK(f.run({build}) == Log{"graphics runs produce", "graphics signals 1",
                                "graphics runs unrelated", "async waits for 1", "async runs first",
                                "async signals 1", "graphics waits for 1", "graphics runs reader",
                                "async runs second", "async signals 2", "graphics waits for 2"});
}

TEST_CASE("graphs of one frame stay in order across the queues", "[render_graph][async_compute]") {
    Frame f;
    const auto preview = [](RenderGraph& graph) { graph.add_pass(draw(graph, "preview")); };
    CHECK(f.run({preview, independent}) ==
          Log{"graphics runs preview", "graphics signals 1", "async waits for 1",
              "graphics runs shadows", "async runs cull", "async signals 1",
              "graphics runs more shadows", "graphics waits for 1", "graphics runs scene"});
}

TEST_CASE("async passes fall back to the graphics queue", "[render_graph][async_compute]") {
    const Log in_order{"graphics runs shadows", "graphics runs cull", "graphics runs more shadows",
                       "graphics runs scene"};
    SECTION("on a device without the queue") {
        CHECK(Frame(false).run({independent}) == in_order);
    }
    SECTION("when it is turned off") {
        Frame f;
        f.allowed = false;
        CHECK(f.run({independent}) == in_order);
    }
    SECTION("for an image of the graphics queue") {
        Frame f;
        const rhi::ImageHandle image =
            f.device.create_image({.width = 64, .height = 32, .format = rhi::Format::D32_SFLOAT});
        const auto build = [image](bool storage) {
            return [image, storage](RenderGraph& graph) {
                const GraphImageHandle depth = graph.import_image(
                    "shadow map",
                    {.image = image, .initial_state = State::ShaderReadOnly, .storage = storage});
                graph.add_pass(compute("fog", PassKind::AsyncCompute, {},
                                       {{.image = depth, .usage = Usage::ComputeRead}}));
            };
        };
        CHECK(f.run({build(false)}) == Log{"graphics runs fog"});
        CHECK(f.run({build(true)}) ==
              Log{"async runs fog", "async signals 1", "graphics waits for 1"});
    }
}

TEST_CASE("a resource of an async pass shares memory with none of its graph",
          "[render_graph][async_compute]") {
    for (const bool supported : {false, true}) {
        CAPTURE(supported);
        Frame f(supported);
        std::vector<std::uint64_t> offsets;
        const auto build = [&](RenderGraph& graph) {
            const GraphBufferHandle early = graph.create_buffer("early", {.size = 256});
            const GraphBufferHandle late = graph.create_buffer("late", {.size = 256});
            graph.add_pass(compute("early", PassKind::AsyncCompute,
                                   {{.buffer = early, .usage = Usage::ComputeWrite}}));
            PassDesc last = compute("late", PassKind::Compute,
                                    {{.buffer = late, .usage = Usage::ComputeWrite}});
            last.execute = [&f, &offsets, &graph, early, late](rhi::CommandList&) {
                offsets = {f.device.place(graph.buffer(early)).offset,
                           f.device.place(graph.buffer(late)).offset};
            };
            graph.add_pass(std::move(last));
        };
        f.run({build});
        REQUIRE(offsets.size() == 2);
        CHECK((offsets[0] == offsets[1]) == !supported);
    }
}
