#include <catch2/catch_test_macros.hpp>

#include <aurore/render_graph/graph.hpp>

using namespace aurore::render_graph;
using aurore::rhi::ImageHandle;
using aurore::rhi::ResourceState;

TEST_CASE("RenderGraph orders a single read-after-write pass pair correctly", "[render_graph]") {
    RenderGraph graph;
    const GraphImageHandle color = graph.import_swapchain_image(ResourceState::Undefined);

    bool write_executed = false;
    bool read_executed = false;

    PassDesc write_pass{};
    write_pass.name = "write_pass";
    write_pass.writes = {{.resource = color, .usage = Usage::ColorAttachment}};
    write_pass.execute = [&](aurore::rhi::CommandList&) {
        CHECK_FALSE(read_executed);
        write_executed = true;
    };

    PassDesc read_pass{};
    read_pass.name = "read_pass";
    read_pass.reads = {{.resource = color, .usage = Usage::Sampled}};
    read_pass.execute = [&](aurore::rhi::CommandList&) {
        CHECK(write_executed);
        read_executed = true;
    };

    // Declared out of dependency order on purpose: the graph must still
    // sequence write_pass before read_pass.
    graph.add_pass(read_pass);
    graph.add_pass(write_pass);
    graph.compile();

    const auto& compiled = graph.compiled_passes();
    REQUIRE(compiled.size() == 2);
    CHECK(compiled[0].name == "write_pass");
    CHECK(compiled[1].name == "read_pass");

    // write_pass: Undefined -> ColorAttachmentWrite.
    REQUIRE(compiled[0].barriers.size() == 1);
    CHECK(compiled[0].barriers[0].before == ResourceState::Undefined);
    CHECK(compiled[0].barriers[0].after == ResourceState::ColorAttachmentWrite);

    // read_pass: ColorAttachmentWrite -> ShaderReadOnly.
    REQUIRE(compiled[1].barriers.size() == 1);
    CHECK(compiled[1].barriers[0].before == ResourceState::ColorAttachmentWrite);
    CHECK(compiled[1].barriers[0].after == ResourceState::ShaderReadOnly);
}

TEST_CASE("RenderGraph derives no redundant barrier when state is unchanged", "[render_graph]") {
    RenderGraph graph;
    const GraphImageHandle color =
        graph.import_swapchain_image(ResourceState::ColorAttachmentWrite);

    PassDesc pass{};
    pass.name = "noop_read";
    pass.reads = {{.resource = color, .usage = Usage::ColorAttachment}};
    pass.execute = [](aurore::rhi::CommandList&) {};
    graph.add_pass(pass);
    graph.compile();

    const auto& compiled = graph.compiled_passes();
    REQUIRE(compiled.size() == 1);
    CHECK(compiled[0].barriers.empty());
}

TEST_CASE("RenderGraph M3 color+depth then present scenario compiles correct order/barriers",
         "[render_graph]") {
    RenderGraph graph;
    const GraphImageHandle color =
        graph.import_swapchain_image(ResourceState::ColorAttachmentWrite);
    const GraphImageHandle depth = graph.import_resource(ImageHandle{.id = 1}, ResourceState::Undefined);

    PassDesc color_depth_pass{};
    color_depth_pass.name = "color_depth";
    color_depth_pass.writes = {
        {.resource = color, .usage = Usage::ColorAttachment},
        {.resource = depth, .usage = Usage::DepthAttachment},
    };
    color_depth_pass.execute = [](aurore::rhi::CommandList&) {};

    PassDesc present_pass{};
    present_pass.name = "present";
    present_pass.reads = {{.resource = color, .usage = Usage::ColorAttachment}};
    present_pass.execute = [](aurore::rhi::CommandList&) {};

    graph.add_pass(color_depth_pass);
    graph.add_pass(present_pass);
    graph.compile();

    const auto& compiled = graph.compiled_passes();
    REQUIRE(compiled.size() == 2);
    CHECK(compiled[0].name == "color_depth");
    CHECK(compiled[1].name == "present");

    // color_depth: color unchanged (already ColorAttachmentWrite, no
    // barrier), depth Undefined -> DepthAttachmentWrite.
    REQUIRE(compiled[0].barriers.size() == 1);
    CHECK(compiled[0].barriers[0].resource == depth);
    CHECK(compiled[0].barriers[0].before == ResourceState::Undefined);
    CHECK(compiled[0].barriers[0].after == ResourceState::DepthAttachmentWrite);

    // present: color already in the state it reads, no barrier needed.
    CHECK(compiled[1].barriers.empty());
}

TEST_CASE("RenderGraph independent passes preserve declaration order as tie-break",
         "[render_graph]") {
    RenderGraph graph;
    const GraphImageHandle a = graph.import_resource(ImageHandle{.id = 1}, ResourceState::Undefined);
    const GraphImageHandle b = graph.import_resource(ImageHandle{.id = 2}, ResourceState::Undefined);

    PassDesc pass_a{};
    pass_a.name = "pass_a";
    pass_a.writes = {{.resource = a, .usage = Usage::TransferDst}};
    pass_a.execute = [](aurore::rhi::CommandList&) {};

    PassDesc pass_b{};
    pass_b.name = "pass_b";
    pass_b.writes = {{.resource = b, .usage = Usage::TransferDst}};
    pass_b.execute = [](aurore::rhi::CommandList&) {};

    graph.add_pass(pass_a);
    graph.add_pass(pass_b);
    graph.compile();

    const auto& compiled = graph.compiled_passes();
    REQUIRE(compiled.size() == 2);
    CHECK(compiled[0].name == "pass_a");
    CHECK(compiled[1].name == "pass_b");
}
