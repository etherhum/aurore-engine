// 0036:T001 (ADR-0034 section 2): the scene renderer's HDR colour and depth targets, its scene pass
// and its post pass, on the stricter test device (which validates bind_group like the backend and
// records the frame's commands).
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <cstring>
#include <glm/gtc/type_ptr.hpp>
#include <stdexcept>
#include <vector>

#include "counting_device.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;

namespace {

using State = rhi::ResourceState;
using Event = test::CountingDevice::FrameEvent;

SceneRendererDesc post_desc(bool entity_id_output = false) {
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    desc.light_culling = false;
    desc.atmosphere = false;
    desc.entity_id_output = entity_id_output;
    return desc;
}

FrameInput sized_frame(std::uint32_t width, std::uint32_t height) {
    FrameInput input;
    input.camera.aspect =
        height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0F;
    input.render_width = width;
    input.render_height = height;
    return input;
}

void record_frame(test::CountingDevice& device, SceneRenderer& renderer, test::ViewGraph& view) {
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { view.record(renderer, cmd); }));
}

} // namespace

TEST_CASE("instance buffer count follows the device frame ring", "[scene_renderer][post]") {
    const auto live = [](std::uint32_t frames) {
        test::CountingDevice device;
        device.frame_count = frames;
        std::size_t count = 0;
        {
            SceneRenderer renderer(device, post_desc());
            count = device.live_buffers();
        }
        CHECK(device.live_buffers() == 0);
        return count;
    };
    const auto single = live(1);
    const auto triple = live(3);
    CHECK(triple == single + 2);
    CHECK_THROWS_AS(live(0), std::logic_error);
}

TEST_CASE("the scene pass renders into transient HDR and depth targets the post pass reads",
          "[scene_renderer][post]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, post_desc());
    test::ViewGraph view(device, 64, 32);

    renderer.begin_frame(sized_frame(64, 32));
    record_frame(device, renderer, view);
    const auto& frame = device.last_frame();
    // The HDR target is cleared to the clear colour with alpha 0 (display-referred).
    REQUIRE(frame.offscreen_renderings.size() == 2);
    const rhi::OffscreenRenderingDesc scene = frame.offscreen_renderings[0];
    CHECK(scene.clear_color[0] == 0.02F);
    CHECK(scene.clear_color[3] == 0.0F);
    CHECK_FALSE(scene.auxiliary_color_image.valid());
    const rhi::ImageDesc* hdr = device.image_desc(scene.color_image);
    const rhi::ImageDesc* depth = device.image_desc(scene.depth_image);
    REQUIRE(hdr != nullptr);
    REQUIRE(depth != nullptr);
    CHECK(hdr->format == rhi::Format::R16G16B16A16_SFLOAT);
    CHECK(hdr->width == 64);
    CHECK(hdr->height == 32);
    CHECK(hdr->usage == (rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled));
    CHECK(depth->format == rhi::Format::D32_SFLOAT);
    CHECK(depth->usage == (rhi::ImageUsage::DepthStencilAttachment | rhi::ImageUsage::Sampled));
    // The post pass writes every pixel of the output: its pipeline, the targets as its inputs, then
    // one full-screen triangle.
    CHECK(frame.offscreen_renderings[1].color_image == view.color);
    CHECK(frame.offscreen_renderings[1].color_ops.load == rhi::LoadOp::Discard);
    const std::vector<test::GroupBind> inputs = frame.pass_binds();
    REQUIRE(inputs.size() == 1);
    CHECK(inputs[0].sampled("scene_color") == scene.color_image);
    CHECK(inputs[0].sampled("scene_depth") == scene.depth_image);
    CHECK(inputs[0].pipeline == frame.bound_pipelines.back());
    const std::vector<Event> expected_tail = {Event::BeginOffscreen, Event::BindPipeline,
                                              Event::Draw, Event::EndRendering, Event::Transition};
    REQUIRE(frame.events.size() >= expected_tail.size());
    CHECK(std::equal(expected_tail.begin(), expected_tail.end(),
                     frame.events.end() - static_cast<std::ptrdiff_t>(expected_tail.size())));
    CHECK(frame.draws == 1);
    // The output ends where ImGui samples it.
    const auto& last = frame.barrier_batches.back().images;
    CHECK(std::ranges::any_of(last, [&](const rhi::ImageBarrier& barrier) {
        return barrier.image == view.color && barrier.after == State::ShaderReadOnly;
    }));
    // No direct transition is left around the scene and the post pass.
    CHECK(frame.image_transitions.empty());

    // The next frame of the same size reuses the targets.
    renderer.begin_frame(sized_frame(64, 32));
    record_frame(device, renderer, view);
    CHECK(device.last_frame().offscreen_renderings[0].color_image == scene.color_image);
    CHECK(device.last_frame().offscreen_renderings[0].depth_image == scene.depth_image);

    // A zero size records neither pass.
    renderer.begin_frame(sized_frame(0, 0));
    record_frame(device, renderer, view);
    CHECK(device.last_frame().offscreen_renderings.empty());
}

TEST_CASE("a view without prepasses records the scene and the post pass only",
          "[scene_renderer][post]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRendererDesc desc = post_desc();
    desc.light_culling = true;
    SceneRenderer renderer(device, desc);
    test::ViewGraph view(device);
    renderer.begin_frame(sized_frame(64, 64));
    REQUIRE(device.render_frame(
        [&](rhi::CommandList& cmd) { view.record(renderer, cmd, {.prepasses = false}); }));
    const auto& passes = device.last_frame().timings;
    REQUIRE(passes.size() == 2);
    CHECK(passes[0].name == "Scene HDR");
    CHECK(passes[1].name == "Post");
    CHECK(device.last_frame().dispatches == 0);
}

TEST_CASE("the output size of a view is the render size", "[scene_renderer][post]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, post_desc(false));
    test::ViewGraph view(device);
    renderer.begin_frame(sized_frame(64, 48));
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
        CHECK_THROWS_AS(view.record(renderer, cmd, {.output_width = 128, .output_height = 48}),
                        std::invalid_argument);
        CHECK_THROWS_AS(view.record(renderer, cmd, {.output_height = 96}), std::invalid_argument);
        view.record(renderer, cmd, {.output_width = 64, .output_height = 48});
    }));
    CHECK(device.last_frame().draws == 1); // the post pass
}

TEST_CASE("a renderer that writes entity ids refuses a view without an id target",
          "[scene_renderer][post]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, post_desc(true));
    test::ViewGraph view(device);
    renderer.begin_frame(sized_frame(64, 64));

    render_graph::TransientPool pool(device);
    render_graph::RenderGraph graph(pool);
    CHECK_THROWS_AS(renderer.add_passes(graph, {}), std::invalid_argument);
    graph.compile();
    CHECK(graph.compiled_passes().empty());

    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
        view.record(renderer, cmd, {.entity_id_clear = {7, 8, 0, 0}});
    }));
    const auto& frame = device.last_frame();
    REQUIRE(frame.offscreen_renderings.size() == 2);
    CHECK(frame.offscreen_renderings[0].auxiliary_color_image == view.ids);
    CHECK(frame.offscreen_renderings[0].auxiliary_ops.store == rhi::StoreOp::Store);
    CHECK(frame.offscreen_renderings[0].auxiliary_clear_color[0] == 7);
    CHECK(frame.offscreen_renderings[0].auxiliary_clear_color[1] == 8);
}

// 0037:T003d (ADR-0036 sections 1 and 4): the scene pass is reverse-Z (its lit pipelines test
// "greater" against a depth cleared to 0, the shadow pipelines keep "less") and the post pass
// reconstructs positions with the reverse-Z matrix and fogs the background to its own distance.
TEST_CASE("the scene renderer draws its views with reverse-Z depth", "[scene_renderer][post]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, post_desc());

    // Every depth-tested colour pipeline is reverse-Z; every depth-only (shadow) one is standard.
    std::size_t reverse = 0;
    std::size_t shadow = 0;
    for (const auto& pipeline : device.graphics_pipeline_depths()) {
        if (!pipeline.depth_test) {
            continue;
        }
        if (pipeline.depth_only) {
            CHECK(pipeline.depth_compare == rhi::CompareOp::Less);
            ++shadow;
        } else {
            CHECK(pipeline.depth_compare == rhi::CompareOp::Greater);
            ++reverse;
        }
    }
    CHECK(reverse > 0);
    CHECK(shadow > 0);

    test::ViewGraph view(device, 64, 32);
    FrameInput input = sized_frame(64, 32);
    input.camera.position = core::Vec3{0.0F, 2.0F, 6.0F};
    input.camera.near_plane = 0.1F;
    input.camera.far_plane = 5000.0F;

    const auto post_word = [](const test::CountingDevice::FrameCommandList& frame,
                              std::size_t word) {
        REQUIRE_FALSE(frame.push_constant_log.empty());
        const std::vector<std::uint8_t>& bytes = frame.push_constant_log.back().second;
        REQUIRE(bytes.size() == 96);
        float value = 0.0F;
        std::memcpy(&value, bytes.data() + (word * 4), sizeof(value));
        return value;
    };

    SECTION("an explicit background fog distance") {
        input.background_fog_distance = 100.0F;
        renderer.begin_frame(input);
        record_frame(device, renderer, view);
        const auto& frame = device.last_frame();
        REQUIRE(frame.offscreen_renderings.size() == 2);
        CHECK(frame.offscreen_renderings[0].clear_depth == kSceneDepthClear);
        CHECK(kSceneDepthClear == 0.0F);
        // The post pass's inverse matrix is the reverse-Z one: it maps depth 1 to the near plane.
        CHECK(frame.push_constant_log.back().first == frame.bound_pipelines.back());
        core::Mat4 inverse{};
        std::memcpy(glm::value_ptr(inverse), frame.push_constant_log.back().second.data(),
                    sizeof(float) * 16);
        const glm::vec4 near_point = inverse * glm::vec4(0.0F, 0.0F, 1.0F, 1.0F);
        const glm::vec4 far_point = inverse * glm::vec4(0.0F, 0.0F, 0.0F, 1.0F);
        const core::Vec3 forward = core::normalize(input.camera.target - input.camera.position);
        CHECK(glm::dot(core::Vec3(near_point) / near_point.w - input.camera.position, forward) ==
              Catch::Approx(0.1F).epsilon(1e-3));
        CHECK(glm::dot(core::Vec3(far_point) / far_point.w - input.camera.position, forward) ==
              Catch::Approx(5000.0F).epsilon(1e-3));
        CHECK(post_word(frame, 22) == 100.0F);
    }
    SECTION("the default fogs the background to the far plane, as before") {
        input.camera.far_plane = 200.0F;
        renderer.begin_frame(input);
        record_frame(device, renderer, view);
        CHECK(post_word(device.last_frame(), 22) == 200.0F);
    }
}
