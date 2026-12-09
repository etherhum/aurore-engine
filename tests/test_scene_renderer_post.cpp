// 0036:T001 (ADR-0034 section 2 and section 6): the pass-input validation of the RHI, and the
// scene renderer's HDR colour and depth targets, its scene pass and its post pass, on the stricter
// test device (which validates bind_pass_inputs like the backend and records the frame's commands).
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <cstring>
#include <glm/gtc/type_ptr.hpp>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "counting_device.hpp"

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

rhi::ImageHandle make_output(test::CountingDevice& device, std::uint32_t width,
                             std::uint32_t height) {
    rhi::ImageDesc desc{};
    desc.width = width;
    desc.height = height;
    desc.format = rhi::Format::R8G8B8A8_SRGB;
    desc.usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled;
    return device.create_image(desc);
}

// A caller's frame as the editor records it: the scene pass, then the post pass on its output.
void record_frame(test::CountingDevice& device, SceneRenderer& renderer, rhi::ImageHandle output) {
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
        renderer.record_scene(cmd, ScenePassTargets{.clear_color = {0.02F, 0.02F, 0.03F}});
        cmd.begin_offscreen_rendering({.color_image = output});
        renderer.draw_post(cmd);
        cmd.end_rendering();
    }));
}

} // namespace

TEST_CASE("pass inputs need a sampled colour image and an optional matching sampled depth",
          "[rhi][pass_inputs]") {
    std::unordered_map<std::uint64_t, rhi::PassInputImageInfo> images;
    const auto info_of =
        [&images](rhi::ImageHandle image) -> std::optional<rhi::PassInputImageInfo> {
        const auto it = images.find(image.id);
        return it != images.end() ? std::optional(it->second) : std::nullopt;
    };
    const auto sampled = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::Sampled;
    const auto depth_sampled = rhi::ImageUsage::DepthStencilAttachment | rhi::ImageUsage::Sampled;
    images[1] = {
        .format = rhi::Format::R16G16B16A16_SFLOAT, .usage = sampled, .width = 8, .height = 4};
    images[2] = {
        .format = rhi::Format::D32_SFLOAT, .usage = depth_sampled, .width = 8, .height = 4};
    images[3] = {.format = rhi::Format::D32_SFLOAT,
                 .usage = rhi::ImageUsage::DepthStencilAttachment,
                 .width = 8,
                 .height = 4};
    images[4] = {
        .format = rhi::Format::D32_SFLOAT, .usage = depth_sampled, .width = 4, .height = 4};
    images[5] = {.format = rhi::Format::R16G16B16A16_SFLOAT,
                 .usage = rhi::ImageUsage::ColorAttachment,
                 .width = 8,
                 .height = 4};
    images[6] = {.format = rhi::Format::R32G32_UINT, .usage = sampled, .width = 8, .height = 4};
    images[7] = {.format = rhi::Format::R16G16B16A16_SFLOAT,
                 .usage = sampled,
                 .width = 8,
                 .height = 4,
                 .array_layers = 2};
    const auto error = [&](std::uint64_t color, std::uint64_t depth) {
        return rhi::pass_inputs_error(
            rhi::PassInputs{.color = {.id = color}, .depth = {.id = depth}}, info_of);
    };

    CHECK(error(1, 2) == nullptr);
    CHECK(error(1, 0) == nullptr);  // the depth is optional
    CHECK(error(0, 2) != nullptr);  // the colour is not
    CHECK(error(99, 0) != nullptr); // not a live create_image image
    CHECK(error(5, 0) != nullptr);  // not sampled
    CHECK(error(6, 0) != nullptr);  // an id target is no colour input
    CHECK(error(2, 0) != nullptr);  // nor is a depth image
    CHECK(error(7, 0) != nullptr);  // one layer only
    CHECK(error(1, 99) != nullptr); // a dead depth
    CHECK(error(1, 1) != nullptr);  // a colour image as the depth
    CHECK(error(1, 3) != nullptr);  // a depth that is not sampled
    CHECK(error(1, 4) != nullptr);  // a depth of another extent
}

TEST_CASE("the scene pass renders into renderer-owned HDR and depth targets the post pass reads",
          "[scene_renderer][post]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, post_desc());
    const rhi::ImageHandle output = make_output(device, 64, 32);

    renderer.begin_frame(sized_frame(64, 32));
    const rhi::ImageHandle hdr = renderer.hdr_target();
    const rhi::ImageHandle depth = renderer.depth_target();
    REQUIRE(hdr.valid());
    REQUIRE(depth.valid());
    const rhi::ImageDesc* hdr_desc = device.image_desc(hdr);
    const rhi::ImageDesc* depth_desc = device.image_desc(depth);
    REQUIRE(hdr_desc != nullptr);
    REQUIRE(depth_desc != nullptr);
    CHECK(hdr_desc->format == rhi::Format::R16G16B16A16_SFLOAT);
    CHECK(hdr_desc->width == 64);
    CHECK(hdr_desc->height == 32);
    CHECK(rhi::has_flag(hdr_desc->usage, rhi::ImageUsage::ColorAttachment));
    CHECK(rhi::has_flag(hdr_desc->usage, rhi::ImageUsage::Sampled));
    CHECK(depth_desc->format == rhi::Format::D32_SFLOAT);
    CHECK(rhi::has_flag(depth_desc->usage, rhi::ImageUsage::DepthStencilAttachment));
    CHECK(rhi::has_flag(depth_desc->usage, rhi::ImageUsage::Sampled));

    record_frame(device, renderer, output);
    const auto& frame = device.last_frame();
    // The scene pass: both targets into their attachment states, rendered with the HDR target
    // cleared to the clear colour with alpha 0 (display-referred), then both to ShaderReadOnly.
    REQUIRE(frame.image_transitions.size() == 4);
    CHECK(frame.image_transitions[0].image == hdr);
    CHECK(frame.image_transitions[0].before == State::Undefined);
    CHECK(frame.image_transitions[0].after == State::ColorAttachmentWrite);
    CHECK(frame.image_transitions[1].image == depth);
    CHECK(frame.image_transitions[1].before == State::Undefined);
    CHECK(frame.image_transitions[1].after == State::DepthAttachmentWrite);
    CHECK(frame.image_transitions[2].image == hdr);
    CHECK(frame.image_transitions[2].after == State::ShaderReadOnly);
    CHECK(frame.image_transitions[3].image == depth);
    CHECK(frame.image_transitions[3].after == State::ShaderReadOnly);
    REQUIRE(frame.offscreen_renderings.size() == 2);
    CHECK(frame.offscreen_renderings[0].color_image == hdr);
    CHECK(frame.offscreen_renderings[0].depth_image == depth);
    CHECK(frame.offscreen_renderings[0].clear_color[0] == 0.02F);
    CHECK(frame.offscreen_renderings[0].clear_color[3] == 0.0F);
    CHECK_FALSE(frame.offscreen_renderings[0].auxiliary_color_image.valid());
    // The post pass: its pipeline, then the targets as its inputs, then one full-screen triangle.
    REQUIRE(frame.pass_input_binds.size() == 1);
    CHECK(frame.pass_input_binds[0].inputs.color == hdr);
    CHECK(frame.pass_input_binds[0].inputs.depth == depth);
    CHECK(frame.pass_input_binds[0].pipeline == frame.bound_pipelines.back());
    const std::vector<Event> expected_tail = {Event::BeginOffscreen, Event::BindPipeline,
                                              Event::BindPassInputs, Event::Draw,
                                              Event::EndRendering};
    REQUIRE(frame.events.size() >= expected_tail.size());
    CHECK(std::equal(expected_tail.begin(), expected_tail.end(),
                     frame.events.end() - static_cast<std::ptrdiff_t>(expected_tail.size())));
    CHECK(frame.draws == 1);

    // The next frame of the same size reuses the targets and starts from ShaderReadOnly.
    renderer.begin_frame(sized_frame(64, 32));
    CHECK(renderer.hdr_target() == hdr);
    record_frame(device, renderer, output);
    REQUIRE(device.last_frame().image_transitions.size() == 4);
    CHECK(device.last_frame().image_transitions[0].before == State::ShaderReadOnly);
    CHECK(device.last_frame().image_transitions[1].before == State::ShaderReadOnly);

    // Without this frame's scene pass the post pass records nothing (it would read stale targets).
    renderer.begin_frame(sized_frame(64, 32));
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { renderer.draw_post(cmd); }));
    CHECK(device.last_frame().pass_input_binds.empty());
    CHECK(device.last_frame().draws == 0);
    device.destroy_image(output);
}

TEST_CASE("the renderer keeps the targets of its two most recent sizes and none for a zero size",
          "[scene_renderer][post]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, post_desc());
    const std::size_t before = device.live_images();

    renderer.begin_frame(sized_frame(64, 32));
    const rhi::ImageHandle first = renderer.hdr_target();
    renderer.begin_frame(sized_frame(16, 16));
    const rhi::ImageHandle second = renderer.hdr_target();
    CHECK_FALSE(second == first);
    renderer.begin_frame(sized_frame(64, 32));
    CHECK(renderer.hdr_target() == first); // the editor's two tabs alternate without recreation
    CHECK(device.live_images() == before + 4);

    // A third size retires the least recently used one (16 x 16), not the one just used.
    renderer.begin_frame(sized_frame(8, 8));
    CHECK(device.live_images() == before + 4);
    CHECK(device.image_desc(second) == nullptr);
    CHECK(device.image_desc(first) != nullptr);
    renderer.begin_frame(sized_frame(64, 32));
    CHECK(renderer.hdr_target() == first);

    // A zero size selects no target: the scene and post passes record nothing.
    renderer.begin_frame(sized_frame(0, 0));
    CHECK_FALSE(renderer.hdr_target().valid());
    CHECK_FALSE(renderer.depth_target().valid());
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
        renderer.record_scene(cmd, {});
        renderer.draw_post(cmd);
    }));
    CHECK(device.last_frame().events.empty());
}

TEST_CASE("a renderer that writes entity ids refuses a scene pass without an id target",
          "[scene_renderer][post]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, post_desc(true));
    renderer.begin_frame(sized_frame(32, 32));
    rhi::ImageDesc id_desc{};
    id_desc.width = 32;
    id_desc.height = 32;
    id_desc.format = rhi::Format::R32G32_UINT;
    id_desc.usage = rhi::ImageUsage::ColorAttachment | rhi::ImageUsage::TransferSrc;
    const rhi::ImageHandle id = device.create_image(id_desc);

    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
        CHECK_THROWS_AS(renderer.record_scene(cmd, {}), std::invalid_argument);
        CHECK(device.last_frame().events.empty());
        renderer.record_scene(cmd,
                              ScenePassTargets{.entity_id = id, .entity_id_clear = {7, 8, 0, 0}});
    }));
    const auto& frame = device.last_frame();
    REQUIRE(frame.offscreen_renderings.size() == 1);
    CHECK(frame.offscreen_renderings[0].auxiliary_color_image == id);
    CHECK(frame.offscreen_renderings[0].auxiliary_clear_color[0] == 7);
    CHECK(frame.offscreen_renderings[0].auxiliary_clear_color[1] == 8);
    device.destroy_image(id);
}

TEST_CASE("the test device validates pass inputs like the backend", "[rhi][pass_inputs]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, post_desc());
    renderer.begin_frame(sized_frame(16, 16));
    const rhi::ImageHandle output = make_output(device, 16, 16);
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
        renderer.record_scene(cmd, {});
        // A colour image as the depth input is refused, a dead image too; nothing is recorded.
        const rhi::PipelineHandle graphics{.id = 1};
        CHECK_THROWS_AS(
            cmd.bind_pass_inputs(graphics, {.color = renderer.hdr_target(), .depth = output}),
            std::invalid_argument);
        CHECK_THROWS_AS(cmd.bind_pass_inputs(graphics, {.color = rhi::ImageHandle{.id = 999999}}),
                        std::invalid_argument);
        CHECK_THROWS_AS(cmd.bind_pass_inputs(graphics, {}), std::invalid_argument);
    }));
    CHECK(device.last_frame().pass_input_binds.empty());
    device.destroy_image(output);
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

    const rhi::ImageHandle output = make_output(device, 64, 32);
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
        record_frame(device, renderer, output);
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
        record_frame(device, renderer, output);
        CHECK(post_word(device.last_frame(), 22) == 200.0F);
    }
    device.destroy_image(output);
}
