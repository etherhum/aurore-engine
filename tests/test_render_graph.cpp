#include <aurore/render_graph/graph.hpp>

#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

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
    write_pass.writes = {
        {.resource = color, .usage = Usage::ColorAttachment, .layer = std::nullopt}};
    write_pass.execute = [&](aurore::rhi::CommandList&) {
        CHECK_FALSE(read_executed);
        write_executed = true;
    };

    PassDesc read_pass{};
    read_pass.name = "read_pass";
    read_pass.reads = {{.resource = color, .usage = Usage::Sampled, .layer = std::nullopt}};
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
    pass.reads = {{.resource = color, .usage = Usage::ColorAttachment, .layer = std::nullopt}};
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
    const GraphImageHandle depth =
        graph.import_resource(ImageHandle{.id = 1}, ResourceState::Undefined);

    PassDesc color_depth_pass{};
    color_depth_pass.name = "color_depth";
    color_depth_pass.writes = {
        {.resource = color, .usage = Usage::ColorAttachment, .layer = std::nullopt},
        {.resource = depth, .usage = Usage::DepthAttachment, .layer = std::nullopt},
    };
    color_depth_pass.execute = [](aurore::rhi::CommandList&) {};

    PassDesc present_pass{};
    present_pass.name = "present";
    present_pass.reads = {
        {.resource = color, .usage = Usage::ColorAttachment, .layer = std::nullopt}};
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
    const GraphImageHandle a =
        graph.import_resource(ImageHandle{.id = 1}, ResourceState::Undefined);
    const GraphImageHandle b =
        graph.import_resource(ImageHandle{.id = 2}, ResourceState::Undefined);

    PassDesc pass_a{};
    pass_a.name = "pass_a";
    pass_a.writes = {{.resource = a, .usage = Usage::TransferDst, .layer = std::nullopt}};
    pass_a.execute = [](aurore::rhi::CommandList&) {};

    PassDesc pass_b{};
    pass_b.name = "pass_b";
    pass_b.writes = {{.resource = b, .usage = Usage::TransferDst, .layer = std::nullopt}};
    pass_b.execute = [](aurore::rhi::CommandList&) {};

    graph.add_pass(pass_a);
    graph.add_pass(pass_b);
    graph.compile();

    const auto& compiled = graph.compiled_passes();
    REQUIRE(compiled.size() == 2);
    CHECK(compiled[0].name == "pass_a");
    CHECK(compiled[1].name == "pass_b");
}

// spec 0009, T008: four sequential DepthAttachmentLayer writes (one per
// shadow cascade, different layers of the same GraphImageHandle) followed
// by one SampledArray read (the color pass sampling all cascades) — the
// derived barrier must fire only once, immediately before the first
// layer write (Undefined -> DepthAttachmentWrite), and once more before
// the read (DepthAttachmentWrite -> ShaderReadOnly); the three
// intermediate layer writes get no barrier at all since the resource is
// already in the DepthAttachmentWrite state they need (plan.md's
// documented expectation — no per-layer state tracking required for this
// access pattern).
TEST_CASE("RenderGraph derives exactly two barriers for N sequential shadow-cascade layer writes "
          "followed by one array read",
          "[render_graph]") {
    RenderGraph graph;
    const GraphImageHandle shadow_map =
        graph.import_resource(ImageHandle{.id = 1}, ResourceState::Undefined);

    std::vector<PassDesc> cascade_passes;
    for (std::uint32_t layer = 0; layer < 4; ++layer) {
        PassDesc pass{};
        pass.name = "cascade_" + std::to_string(layer);
        pass.writes = {
            {.resource = shadow_map, .usage = Usage::DepthAttachmentLayer, .layer = layer}};
        pass.execute = [](aurore::rhi::CommandList&) {};
        cascade_passes.push_back(std::move(pass));
    }

    PassDesc color_pass{};
    color_pass.name = "color";
    color_pass.reads = {
        {.resource = shadow_map, .usage = Usage::SampledArray, .layer = std::nullopt}};
    color_pass.execute = [](aurore::rhi::CommandList&) {};

    for (auto& pass : cascade_passes) {
        graph.add_pass(pass);
    }
    graph.add_pass(color_pass);
    graph.compile();

    const auto& compiled = graph.compiled_passes();
    REQUIRE(compiled.size() == 5);
    CHECK(compiled[0].name == "cascade_0");
    CHECK(compiled[1].name == "cascade_1");
    CHECK(compiled[2].name == "cascade_2");
    CHECK(compiled[3].name == "cascade_3");
    CHECK(compiled[4].name == "color");

    // First layer write: Undefined -> DepthAttachmentWrite.
    REQUIRE(compiled[0].barriers.size() == 1);
    CHECK(compiled[0].barriers[0].before == ResourceState::Undefined);
    CHECK(compiled[0].barriers[0].after == ResourceState::DepthAttachmentWrite);

    // Remaining layer writes: already DepthAttachmentWrite, no barrier.
    CHECK(compiled[1].barriers.empty());
    CHECK(compiled[2].barriers.empty());
    CHECK(compiled[3].barriers.empty());

    // Array read: DepthAttachmentWrite -> ShaderReadOnly, exactly once.
    REQUIRE(compiled[4].barriers.size() == 1);
    CHECK(compiled[4].barriers[0].before == ResourceState::DepthAttachmentWrite);
    CHECK(compiled[4].barriers[0].after == ResourceState::ShaderReadOnly);
}

TEST_CASE("ResourceAccess::layer defaults to nullopt (whole-resource access)", "[render_graph]") {
    const ResourceAccess access{
        .resource = GraphImageHandle{.id = 1}, .usage = Usage::Sampled, .layer = std::nullopt};
    CHECK_FALSE(access.layer.has_value());

    const ResourceAccess layered_access{
        .resource = GraphImageHandle{.id = 1}, .usage = Usage::DepthAttachmentLayer, .layer = 2};
    REQUIRE(layered_access.layer.has_value());
    CHECK(*layered_access.layer == 2);
}
