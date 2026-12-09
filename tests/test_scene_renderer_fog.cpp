// 0036:T002 (ADR-0034 sections 1, 4 and 6): the scene renderer's volumetric fog on the stricter
// test device: what a frame binds and uploads, the injection and integration passes with their
// transitions (the shadow map moved around the injection), when the integrated volume is bound and
// sampled by the post pass, the volumes following the render size, and that a scene without fog
// and a preview renderer touch none of it.
#include <aurore/lighting/fog.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <cstring>
#include <vector>

#include "counting_device.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;

namespace {

using State = rhi::ResourceState;

SceneRendererDesc fog_desc(bool atmosphere = true) {
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    desc.light_culling = false; // only the fog passes dispatch
    desc.atmosphere = atmosphere;
    return desc;
}

FrameInput fog_frame(const lighting::FogSettings* fog, std::uint32_t width = 64,
                     std::uint32_t height = 36) {
    FrameInput input;
    input.camera.aspect = static_cast<float>(width) / static_cast<float>(height);
    input.render_width = width;
    input.render_height = height;
    input.fog = fog;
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

// begin_frame then one frame through the direct path, the scene pass and the post pass.
const auto& run_frame(test::CountingDevice& device, SceneRenderer& renderer,
                      const FrameInput& input) {
    const rhi::ImageHandle output = make_output(device, input.render_width, input.render_height);
    renderer.begin_frame(input);
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
        renderer.record_prepasses(cmd);
        renderer.record_scene(cmd, ScenePassTargets{});
        cmd.begin_offscreen_rendering({.color_image = output});
        renderer.draw_post(cmd);
        cmd.end_rendering();
    }));
    return device.last_frame();
}

lighting::FogParams uploaded_record(const test::CountingDevice& device) {
    lighting::FogParams params{};
    REQUIRE(device.fog_bytes().size() == sizeof(params));
    std::memcpy(&params, device.fog_bytes().data(), sizeof(params));
    return params;
}

// The post pass's fog flags word (post_process.frag.slang's PushConstants offset 76): the last
// push of 96 bytes the frame recorded.
std::uint32_t post_fog_flags(const test::CountingDevice::FrameCommandList& frame) {
    for (auto it = frame.push_constant_log.rbegin(); it != frame.push_constant_log.rend(); ++it) {
        if (it->second.size() == 96) {
            std::uint32_t flags = 0;
            std::memcpy(&flags, it->second.data() + 76, sizeof(flags));
            return flags;
        }
    }
    FAIL("no post-pass push constants recorded");
    return 0;
}

// The injection's push constants (fog_inject.comp.slang's PushConstants, 128 bytes): the last
// push of that size the frame recorded, as 32 words.
std::vector<std::uint32_t> inject_push(const test::CountingDevice::FrameCommandList& frame) {
    for (auto it = frame.push_constant_log.rbegin(); it != frame.push_constant_log.rend(); ++it) {
        if (it->second.size() == 128) {
            std::vector<std::uint32_t> words(32);
            std::memcpy(words.data(), it->second.data(), 128);
            return words;
        }
    }
    FAIL("no fog injection push constants recorded");
    return {};
}

constexpr std::uint32_t kInjectHistory = 2; // fog_inject.comp.slang's kFogInjectHistory

std::uint32_t inject_flags(const test::CountingDevice::FrameCommandList& frame) {
    return inject_push(frame)[11];
}

float inject_float(const test::CountingDevice::FrameCommandList& frame, std::size_t word) {
    float value = 0.0F;
    const std::vector<std::uint32_t> words = inject_push(frame);
    std::memcpy(&value, &words[word], sizeof(value));
    return value;
}

} // namespace

TEST_CASE("a frame without fog binds the placeholder, uploads a zeroed record and records no pass",
          "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, fog_desc());

    const auto& frame = run_frame(device, renderer, fog_frame(nullptr));
    CHECK(frame.compute_binds.empty());
    CHECK(frame.dispatches == 0);
    CHECK(device.fog_binds() == 1);
    CHECK_FALSE(device.bound_fog().valid());
    CHECK(device.fog_uploads() == 1);
    CHECK(uploaded_record(device).flags == 0);
    CHECK_FALSE(renderer.frame_stats().fog_active);
    CHECK(post_fog_flags(frame) == 0);

    // Invalid settings count as no fog.
    const lighting::FogSettings invalid{.density = -1.0F};
    const auto& invalid_frame = run_frame(device, renderer, fog_frame(&invalid));
    CHECK(invalid_frame.dispatches == 0);
    CHECK(uploaded_record(device).flags == 0);
    CHECK_FALSE(renderer.frame_stats().fog_active);
}

TEST_CASE("the first fog frame writes the volumes, which the next frame binds and samples",
          "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, fog_desc());
    const lighting::FogSettings settings{.density = 0.05F, .anisotropy = 0.6F};

    const auto& first = run_frame(device, renderer, fog_frame(&settings));
    const lighting::FogParams record = uploaded_record(device);
    CHECK(record.flags == lighting::kFogFlagHasFog);
    CHECK(record.density == settings.density);
    CHECK(record.anisotropy == settings.anisotropy);
    CHECK(record.slice_count == lighting::kFogVolumeSliceCount);
    CHECK(renderer.frame_stats().fog_active);
    // Not yet written when the frame began: the placeholder stays bound and the post pass applies
    // the analytic fog only.
    CHECK_FALSE(device.bound_fog().valid());
    CHECK_FALSE(renderer.frame_stats().fog_volume_bound);
    CHECK(renderer.frame_stats().fog_volume_recorded);
    CHECK(post_fog_flags(first) == 0);

    // Two dispatches: the injection writes the injected volume through the storage-volume slot,
    // the integration samples it and writes the integrated volume.
    CHECK(first.dispatches == 2);
    REQUIRE(first.compute_binds.size() == 2);
    const rhi::ImageHandle injected = first.compute_binds[0].resources.storage_volume.image;
    REQUIRE(injected.valid());
    CHECK_FALSE(first.compute_binds[0].resources.sampled_volume.image.valid());
    CHECK(first.compute_binds[1].resources.sampled_volume.image == injected);
    const rhi::ImageHandle integrated = first.compute_binds[1].resources.storage_volume.image;
    REQUIRE(integrated.valid());
    CHECK_FALSE(integrated == injected);
    CHECK_FALSE(first.compute_binds[0].pipeline == first.compute_binds[1].pipeline);

    struct Expected {
        rhi::ImageHandle image;
        State before;
        State after;
    };
    const std::vector<Expected> expected = {
        {injected, State::Undefined, State::ComputeWrite},
        {injected, State::ComputeWrite, State::ComputeShaderReadOnly},
        {integrated, State::Undefined, State::ComputeWrite},
        {integrated, State::ComputeWrite, State::ShaderReadOnly},
    };
    REQUIRE(first.transitions.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CAPTURE(i);
        CHECK(first.transitions[i].image == expected[i].image);
        CHECK(first.transitions[i].before == expected[i].before);
        CHECK(first.transitions[i].after == expected[i].after);
    }
    // The shadow map goes to the compute read state around the injection and back to the
    // fragment read state for the lit draws.
    const rhi::ImageHandle shadow_map = device.shadow_map_image();
    std::vector<test::CountingDevice::ImageTransition> shadow_moves;
    for (const auto& transition : first.image_transitions) {
        if (transition.image == shadow_map) {
            shadow_moves.push_back(transition);
        }
    }
    REQUIRE(shadow_moves.size() == 2);
    CHECK(shadow_moves[0].after == State::ComputeShaderReadOnly);
    CHECK(shadow_moves[1].before == State::ComputeShaderReadOnly);
    CHECK(shadow_moves[1].after == State::ShaderReadOnly);

    CHECK_FALSE(renderer.frame_stats().fog_history_used);
    CHECK((inject_flags(first) & kInjectHistory) == 0);

    // The next frame binds the integrated volume and tells the post pass to sample it. Its
    // injection writes the other injected volume and reads the first one as its history (0036:
    // T002a): the camera and the settings did not change.
    const auto& second = run_frame(device, renderer, fog_frame(&settings));
    CHECK(device.bound_fog() == integrated);
    CHECK(renderer.frame_stats().fog_volume_bound);
    CHECK(renderer.frame_stats().fog_history_used);
    CHECK(post_fog_flags(second) == 1);
    CHECK((inject_flags(second) & kInjectHistory) != 0);
    REQUIRE(second.compute_binds.size() == 2);
    const rhi::ImageHandle injected_b = second.compute_binds[0].resources.storage_volume.image;
    CHECK_FALSE(injected_b == injected);
    CHECK(second.compute_binds[0].resources.sampled_volume.image == injected);
    CHECK(second.compute_binds[1].resources.sampled_volume.image == injected_b);
    REQUIRE(second.transitions.size() == 4);
    CHECK(second.transitions[0].image == injected_b);
    CHECK(second.transitions[0].before == State::Undefined);
    CHECK(second.transitions[2].image == integrated);
    CHECK(second.transitions[2].before == State::ShaderReadOnly);

    // The third frame writes the first injected volume again, from its resting read state.
    const auto& third = run_frame(device, renderer, fog_frame(&settings));
    REQUIRE(third.compute_binds.size() == 2);
    CHECK(third.compute_binds[0].resources.storage_volume.image == injected);
    CHECK(third.compute_binds[0].resources.sampled_volume.image == injected_b);
    CHECK(third.transitions[0].before == State::ComputeShaderReadOnly);

    // The volumes are 8-pixel tiles of the render size by the slice count.
    const auto info = device.sampled_image_info(integrated);
    REQUIRE(info.has_value());
    CHECK(info->width == 8);
    CHECK(info->height == 5);
    CHECK(info->depth == lighting::kFogVolumeSliceCount);
}

TEST_CASE("a new render size recreates the fog volumes and falls back to the analytic fog once",
          "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, fog_desc());
    const lighting::FogSettings settings{};

    static_cast<void>(run_frame(device, renderer, fog_frame(&settings)));
    const auto& bound_frame = run_frame(device, renderer, fog_frame(&settings));
    const rhi::ImageHandle old_volume = device.bound_fog();
    REQUIRE(old_volume.valid());
    CHECK(post_fog_flags(bound_frame) == 1);

    const auto& resized = run_frame(device, renderer, fog_frame(&settings, 128, 72));
    CHECK_FALSE(device.bound_fog().valid());
    CHECK(post_fog_flags(resized) == 0);
    REQUIRE(resized.compute_binds.size() == 2);
    const rhi::ImageHandle new_volume = resized.compute_binds[1].resources.storage_volume.image;
    CHECK_FALSE(new_volume == old_volume);
    CHECK_FALSE(device.sampled_image_info(old_volume).has_value()); // retired
    const auto info = device.sampled_image_info(new_volume);
    REQUIRE(info.has_value());
    CHECK(info->width == 16);
    CHECK(info->height == 9);

    static_cast<void>(run_frame(device, renderer, fog_frame(&settings, 128, 72)));
    CHECK(device.bound_fog() == new_volume);
}

TEST_CASE("the fog volumes follow a view wider than 2048 pixels", "[scene_renderer][fog]") {
    // 0036:T002c (KI-0021): a maximized editor on a 4K monitor; the volumes were refused at the
    // RHI's former 256-texel limit.
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, fog_desc());
    const lighting::FogSettings settings{};

    const auto& first = run_frame(device, renderer, fog_frame(&settings, 3840, 2160));
    REQUIRE(first.compute_binds.size() == 2);
    const rhi::ImageHandle volume = first.compute_binds[1].resources.storage_volume.image;
    const auto info = device.sampled_image_info(volume);
    REQUIRE(info.has_value());
    CHECK(info->width == 480);
    CHECK(info->height == 270);
    CHECK(info->depth == lighting::kFogVolumeSliceCount);

    const auto& second = run_frame(device, renderer, fog_frame(&settings, 3840, 2160));
    CHECK(device.bound_fog() == volume);
    CHECK(renderer.frame_stats().fog_volume_bound);
    CHECK(post_fog_flags(second) == 1);
}

TEST_CASE("a refused fog volume is not retried every frame and the analytic fog applies",
          "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, fog_desc());
    const lighting::FogSettings settings{};

    device.fail_sampled_image_at(1);
    const std::size_t before = device.sampled_image_attempts();
    const auto& refused = run_frame(device, renderer, fog_frame(&settings));
    // One attempt: the creation stops at the first refused volume.
    CHECK(device.sampled_image_attempts() == before + 1);
    CHECK(refused.dispatches == 0);
    CHECK(renderer.frame_stats().fog_active);
    CHECK_FALSE(renderer.frame_stats().fog_volume_bound);
    CHECK_FALSE(device.bound_fog().valid());
    CHECK(uploaded_record(device).flags == lighting::kFogFlagHasFog); // the analytic fog
    CHECK(post_fog_flags(refused) == 0);

    // Later frames of the same size neither retry nor dispatch.
    for (int i = 0; i < 3; ++i) {
        const auto& again = run_frame(device, renderer, fog_frame(&settings));
        CHECK(again.dispatches == 0);
    }
    CHECK(device.sampled_image_attempts() == before + 1);

    // A new render size tries again, and succeeds.
    const auto& resized = run_frame(device, renderer, fog_frame(&settings, 128, 72));
    CHECK(device.sampled_image_attempts() == before + 4);
    CHECK(resized.dispatches == 2);
    static_cast<void>(run_frame(device, renderer, fog_frame(&settings, 128, 72)));
    CHECK(renderer.frame_stats().fog_volume_bound);
}

TEST_CASE(
    "fog that is removed binds the placeholder and a renderer's destruction clears the record",
    "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    const lighting::FogSettings settings{};
    {
        SceneRenderer renderer(device, fog_desc());
        static_cast<void>(run_frame(device, renderer, fog_frame(&settings)));
        static_cast<void>(run_frame(device, renderer, fog_frame(&settings)));
        REQUIRE(device.bound_fog().valid());

        const auto& cleared = run_frame(device, renderer, fog_frame(nullptr));
        CHECK(cleared.dispatches == 0);
        CHECK_FALSE(device.bound_fog().valid());
        CHECK(uploaded_record(device).flags == 0);

        static_cast<void>(run_frame(device, renderer, fog_frame(&settings)));
        REQUIRE(uploaded_record(device).flags == lighting::kFogFlagHasFog);
    }
    CHECK(uploaded_record(device).flags == 0);
    CHECK_FALSE(device.bound_fog().valid());
}

TEST_CASE("a preview renderer never touches the device-global fog", "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    const lighting::FogSettings settings{};

    // Created without the atmosphere (as the editor's previews are): no fog pipeline at all.
    SceneRenderer preview(device, fog_desc(false));
    FrameInput input = fog_frame(&settings);
    input.upload_environment = false;
    const auto& frame = run_frame(device, preview, input);
    CHECK(frame.dispatches == 0);
    CHECK(device.fog_binds() == 0);
    CHECK(device.fog_uploads() == 0);
    CHECK_FALSE(preview.frame_stats().fog_active);

    // A renderer without the fog pipelines uploads no fog even when its frame owns the
    // environment: the record says "no fog".
    SceneRenderer no_pipelines(device, fog_desc(false));
    const auto& owned = run_frame(device, no_pipelines, fog_frame(&settings));
    CHECK(owned.dispatches == 0);
    CHECK(uploaded_record(device).flags == 0);
}

TEST_CASE("the fog history is dropped on a reset, a settings, exposure or size change and a camera "
          "cut",
          "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, fog_desc());
    const lighting::FogSettings settings{};
    const auto history_used = [&](const FrameInput& input) {
        static_cast<void>(run_frame(device, renderer, input));
        return renderer.frame_stats().fog_history_used;
    };

    FrameInput input = fog_frame(&settings);
    CHECK_FALSE(history_used(input)); // the first frame has no history
    CHECK(history_used(input));

    FrameInput reset = input;
    reset.reset_fog_history = true; // a scene load, Play start or Stop
    CHECK_FALSE(history_used(reset));
    CHECK(history_used(input));

    lighting::FogSettings denser = settings;
    denser.density *= 2.0F;
    CHECK_FALSE(history_used(fog_frame(&denser)));
    CHECK(history_used(fog_frame(&denser)));

    FrameInput darker = fog_frame(&denser);
    darker.ev100 = 12.0F;
    CHECK_FALSE(history_used(darker));
    CHECK(history_used(darker));

    // A small step keeps the history, a jump or a sharp turn is a cut.
    FrameInput moved = darker;
    moved.camera.position.x += 0.5F;
    moved.camera.target.x += 0.5F;
    CHECK(history_used(moved));
    FrameInput jumped = moved;
    jumped.camera.position.x += lighting::kFogHistoryCutDistance * 2.0F;
    jumped.camera.target.x += lighting::kFogHistoryCutDistance * 2.0F;
    CHECK_FALSE(history_used(jumped));
    CHECK(history_used(jumped));
    FrameInput turned = jumped;
    turned.camera.target = turned.camera.position + core::Vec3(1.0F, 0.0F, 0.0F);
    CHECK_FALSE(history_used(turned));
    CHECK(history_used(turned));

    // A frame without fog in between, and a new size.
    static_cast<void>(run_frame(device, renderer, fog_frame(nullptr)));
    CHECK_FALSE(history_used(turned));
    FrameInput resized = turned;
    resized.render_width = 128;
    resized.render_height = 72;
    resized.camera.aspect = 128.0F / 72.0F;
    CHECK_FALSE(history_used(resized));
    CHECK(history_used(resized));
}

TEST_CASE("the fog injection is jittered per frame and its noise drifts with the frame's time",
          "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, fog_desc());
    const lighting::FogSettings settings{
        .noise_strength = 0.5F, .noise_scale = 8.0F, .wind = {2.0F, 0.0F, -1.0F}};
    const lighting::FogParams params = lighting::make_fog_params(settings);

    std::vector<float> jitters;
    for (std::uint64_t frame = 0; frame < lighting::kFogJitterSequenceLength; ++frame) {
        FrameInput input = fog_frame(&settings);
        input.time_seconds = 10.0 * static_cast<double>(frame);
        const auto& recorded = run_frame(device, renderer, input);
        CAPTURE(frame);
        CHECK(renderer.frame_stats().fog_jitter == lighting::fog_frame_jitter(frame));
        CHECK(inject_float(recorded, 7) == renderer.frame_stats().fog_jitter);
        const glm::vec3 offset = lighting::fog_noise_offset(params, input.time_seconds);
        CHECK(inject_float(recorded, 15) == offset.x);
        CHECK(inject_float(recorded, 19) == offset.y);
        CHECK(inject_float(recorded, 23) == offset.z);
        jitters.push_back(renderer.frame_stats().fog_jitter);
    }
    // Every jitter of the sequence is distinct and inside the slice.
    std::ranges::sort(jitters);
    CHECK(std::ranges::adjacent_find(jitters) == jitters.end());
    CHECK(jitters.front() > 0.0F);
    CHECK(jitters.back() < 1.0F);
}

TEST_CASE(
    "the fog injection reads the frame's light clusters only when the culling pass wrote them",
    "[scene_renderer][fog]") {
    constexpr std::uint32_t kInjectPointLights = 4; // fog_inject.comp.slang's kFogInjectPointLights
    const lighting::FogSettings settings{.density = 0.05F};
    const auto barriers_into_compute_reads = [](const test::CountingDevice::FrameCommandList& f) {
        std::vector<std::uint32_t> dispatches_before;
        for (const auto& barrier : f.memory_barriers) {
            if (barrier.before == State::ComputeWrite &&
                barrier.after == State::ComputeShaderReadOnly) {
                dispatches_before.push_back(barrier.dispatches_before);
            }
        }
        return dispatches_before;
    };

    SECTION("with the culling pass: the clusters are ordered before the injection, which gets the "
            "clusters' depth range") {
        test::CountingDevice device;
        device.enable_frames(true);
        SceneRendererDesc desc = fog_desc();
        desc.light_culling = true;
        SceneRenderer renderer(device, desc);
        FrameInput input = fog_frame(&settings);
        input.camera.near_plane = 0.2F;
        input.camera.far_plane = 350.0F;
        const auto& frame = run_frame(device, renderer, input);
        // The culling dispatch, then the injection and the integration.
        CHECK(frame.dispatches == 3);
        CHECK((inject_flags(frame) & kInjectPointLights) != 0);
        CHECK(inject_float(frame, 27) == 0.2F);
        // The clusters' range (ADR-0036 section 4), not the 350 m far plane: no point light
        // reaches beyond kMinClusterRange here.
        CHECK(inject_float(frame, 31) == kMinClusterRange);
        // After the culling dispatch and before the injection's.
        CHECK(barriers_into_compute_reads(frame) == std::vector<std::uint32_t>{1});
    }

    SECTION("without it: no point lights and no barrier") {
        test::CountingDevice device;
        device.enable_frames(true);
        SceneRenderer renderer(device, fog_desc());
        const auto& frame = run_frame(device, renderer, fog_frame(&settings));
        CHECK(frame.dispatches == 2);
        CHECK((inject_flags(frame) & kInjectPointLights) == 0);
        CHECK(barriers_into_compute_reads(frame).empty());
    }
}