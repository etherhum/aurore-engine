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
#include <iterator>
#include <span>
#include <vector>

#include "counting_device.hpp"
#include "frame_block.hpp"
#include "view_graph.hpp"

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

// begin_frame then the whole frame.
const auto& run_frame(test::CountingDevice& device, SceneRenderer& renderer,
                      const FrameInput& input) {
    test::ViewGraph view(device, input.render_width, input.render_height);
    renderer.begin_frame(input);
    REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { view.record(renderer, cmd); }));
    return device.last_frame();
}

// The barriers the graph placed on `image`, in order.
std::vector<rhi::ImageBarrier> image_barriers(const test::CountingDevice::FrameCommandList& frame,
                                              rhi::ImageHandle image) {
    std::vector<rhi::ImageBarrier> found;
    for (const auto& batch : frame.barrier_batches) {
        std::ranges::copy_if(batch.images, std::back_inserter(found),
                             [&](const rhi::ImageBarrier& b) { return b.image == image; });
    }
    return found;
}

// The fog record and the fog volume of the renderer's frame block (an invalid handle for the black
// stand-in).
lighting::FogParams fog_record(const test::CountingDevice& device, SceneRenderer& renderer) {
    return test::FrameBlock(device, renderer).fog();
}
rhi::ImageHandle fog_volume(const test::CountingDevice& device, SceneRenderer& renderer) {
    return test::FrameBlock(device, renderer).image("fog_volume");
}

// The fog passes' own binds: every pass block but the post pass's.
std::vector<test::GroupBind> fog_pass_binds(const test::CountingDevice::FrameCommandList& frame) {
    std::vector<test::GroupBind> binds = frame.pass_binds();
    std::erase_if(binds,
                  [](const test::GroupBind& bind) { return bind.sampled("scene_color").valid(); });
    return binds;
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

TEST_CASE("a frame without fog has a black volume and a zeroed record and records no pass",
          "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, fog_desc());

    const auto& frame = run_frame(device, renderer, fog_frame(nullptr));
    CHECK(fog_pass_binds(frame).empty());
    CHECK(frame.dispatches == 0);
    CHECK_FALSE(fog_volume(device, renderer).valid());
    CHECK(fog_record(device, renderer).flags == 0);
    CHECK_FALSE(renderer.frame_stats().fog_active);
    CHECK(post_fog_flags(frame) == 0);

    // Invalid settings count as no fog.
    const lighting::FogSettings invalid{.density = -1.0F};
    const auto& invalid_frame = run_frame(device, renderer, fog_frame(&invalid));
    CHECK(invalid_frame.dispatches == 0);
    CHECK(fog_record(device, renderer).flags == 0);
    CHECK_FALSE(renderer.frame_stats().fog_active);
}

TEST_CASE("the first fog frame writes the volumes, which the next frame binds and samples",
          "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, fog_desc());
    const lighting::FogSettings settings{.density = 0.05F, .anisotropy = 0.6F};

    const auto& first = run_frame(device, renderer, fog_frame(&settings));
    const lighting::FogParams record = fog_record(device, renderer);
    CHECK(record.flags == lighting::kFogFlagHasFog);
    CHECK(record.density == settings.density);
    CHECK(record.anisotropy == settings.anisotropy);
    CHECK(record.slice_count == lighting::kFogVolumeSliceCount);
    CHECK(renderer.frame_stats().fog_active);
    // Not yet written when the frame began: the placeholder stays bound and the post pass applies
    // the analytic fog only.
    CHECK_FALSE(fog_volume(device, renderer).valid());
    CHECK_FALSE(renderer.frame_stats().fog_volume_bound);
    CHECK(renderer.frame_stats().fog_volume_recorded);
    CHECK(post_fog_flags(first) == 0);

    // Two dispatches: the injection writes the injected volume in its pass block,
    // the integration samples it and writes the integrated volume.
    CHECK(first.dispatches == 2);
    const std::vector<test::GroupBind> first_binds = fog_pass_binds(first);
    REQUIRE(first_binds.size() == 2);
    const rhi::ImageHandle injected = first_binds[0].storage("destination");
    REQUIRE(injected.valid());
    // There is no history yet: the black volume takes its slot.
    CHECK(first_binds[0].sampled("history") ==
          test::FrameBlock(device, renderer).values().sampled("fog_volume"));
    CHECK(first_binds[1].sampled("injected") == injected);
    const rhi::ImageHandle integrated = first_binds[1].storage("destination");
    REQUIRE(integrated.valid());
    CHECK_FALSE(integrated == injected);
    CHECK_FALSE(first_binds[0].pipeline == first_binds[1].pipeline);

    using Changes = test::CountingDevice::FrameCommandList::StateChanges;
    CHECK(first.state_changes(injected) ==
          Changes{{State::Undefined, State::ComputeWrite},
                  {State::ComputeWrite, State::ComputeShaderReadOnly}});
    CHECK(first.state_changes(integrated) == Changes{{State::Undefined, State::ComputeWrite},
                                                     {State::ComputeWrite, State::ShaderReadOnly}});
    CHECK(first.transitions.empty()); // no pass places its own
    // Nothing has drawn the shadow map yet, so the first frame clears its layers. It then goes to
    // the compute read state for the injection and to the fragment read state for the lit draws.
    const rhi::ImageHandle shadow_map =
        test::FrameBlock(device, renderer).values().sampled("shadow_map");
    const std::vector<rhi::ImageBarrier> shadow_moves = image_barriers(first, shadow_map);
    // The injection reads it, and the lights, through the frame block, bound before its own.
    REQUIRE_FALSE(first.group_binds.empty());
    CHECK(first.group_binds[0].group == "frame");
    CHECK(first.group_binds[0].pipeline == first_binds[0].pipeline);
    CHECK(first.group_binds[0].sampled("shadow_map") == shadow_map);
    // The cascades move together: a barrier between two would make the second wait.
    REQUIRE(shadow_moves.size() == 3);
    CHECK(shadow_moves[0].range.layer_count == shadows::kCascadeCount);
    CHECK(shadow_moves[0].before == State::Undefined);
    CHECK(shadow_moves[0].after == State::DepthAttachmentWrite);
    const std::span last_moves = std::span(shadow_moves).last(2);
    CHECK(last_moves[0].range.layer_count == shadows::kCascadeCount);
    CHECK(last_moves[0].after == State::ComputeShaderReadOnly);
    CHECK(last_moves[1].before == State::ComputeShaderReadOnly);
    CHECK(last_moves[1].after == State::ShaderReadOnly);

    CHECK_FALSE(renderer.frame_stats().fog_history_used);
    CHECK((inject_flags(first) & kInjectHistory) == 0);

    // The next frame binds the integrated volume and tells the post pass to sample it. Its
    // injection writes the other injected volume and reads the first one as its history (0036:
    // T002a): the camera and the settings did not change.
    const auto& second = run_frame(device, renderer, fog_frame(&settings));
    CHECK(image_barriers(second, shadow_map).size() == 2); // it is not cleared again
    CHECK(fog_volume(device, renderer) == integrated);
    CHECK(renderer.frame_stats().fog_volume_bound);
    CHECK(renderer.frame_stats().fog_history_used);
    CHECK(post_fog_flags(second) == 1);
    CHECK((inject_flags(second) & kInjectHistory) != 0);
    const std::vector<test::GroupBind> second_binds = fog_pass_binds(second);
    REQUIRE(second_binds.size() == 2);
    const rhi::ImageHandle injected_b = second_binds[0].storage("destination");
    CHECK_FALSE(injected_b == injected);
    CHECK(second_binds[0].sampled("history") == injected);
    CHECK(second_binds[1].sampled("injected") == injected_b);
    CHECK(second.state_changes(injected_b).front() ==
          std::pair{State::Undefined, State::ComputeWrite});
    CHECK(second.state_changes(injected).empty()); // the history already rests where it is read
    CHECK(second.state_changes(integrated).front() ==
          std::pair{State::ShaderReadOnly, State::ComputeWrite});

    // The third frame writes the first injected volume again, from its resting read state.
    const auto& third = run_frame(device, renderer, fog_frame(&settings));
    const std::vector<test::GroupBind> third_binds = fog_pass_binds(third);
    REQUIRE(third_binds.size() == 2);
    CHECK(third_binds[0].storage("destination") == injected);
    CHECK(third_binds[0].sampled("history") == injected_b);
    CHECK(third.state_changes(injected).front() ==
          std::pair{State::ComputeShaderReadOnly, State::ComputeWrite});

    // The volumes are 8-pixel tiles of the render size by the slice count.
    const auto* info = device.sampled_image_desc(integrated);
    REQUIRE(info != nullptr);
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
    const rhi::ImageHandle old_volume = fog_volume(device, renderer);
    REQUIRE(old_volume.valid());
    CHECK(post_fog_flags(bound_frame) == 1);

    const auto& resized = run_frame(device, renderer, fog_frame(&settings, 128, 72));
    CHECK_FALSE(fog_volume(device, renderer).valid());
    CHECK(post_fog_flags(resized) == 0);
    const std::vector<test::GroupBind> resized_binds = fog_pass_binds(resized);
    REQUIRE(resized_binds.size() == 2);
    const rhi::ImageHandle new_volume = resized_binds[1].storage("destination");
    CHECK_FALSE(new_volume == old_volume);
    CHECK(device.sampled_image_desc(old_volume) == nullptr); // retired
    const auto* info = device.sampled_image_desc(new_volume);
    REQUIRE(info != nullptr);
    CHECK(info->width == 16);
    CHECK(info->height == 9);

    static_cast<void>(run_frame(device, renderer, fog_frame(&settings, 128, 72)));
    CHECK(fog_volume(device, renderer) == new_volume);
}

TEST_CASE("the fog volumes follow a view wider than 2048 pixels", "[scene_renderer][fog]") {
    // 0036:T002c (KI-0021): a maximized editor on a 4K monitor; the volumes were refused at the
    // RHI's former 256-texel limit.
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRenderer renderer(device, fog_desc());
    const lighting::FogSettings settings{};

    const auto& first = run_frame(device, renderer, fog_frame(&settings, 3840, 2160));
    const std::vector<test::GroupBind> first_binds = fog_pass_binds(first);
    REQUIRE(first_binds.size() == 2);
    const rhi::ImageHandle volume = first_binds[1].storage("destination");
    const auto* info = device.sampled_image_desc(volume);
    REQUIRE(info != nullptr);
    CHECK(info->width == 480);
    CHECK(info->height == 270);
    CHECK(info->depth == lighting::kFogVolumeSliceCount);

    const auto& second = run_frame(device, renderer, fog_frame(&settings, 3840, 2160));
    CHECK(fog_volume(device, renderer) == volume);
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
    CHECK_FALSE(fog_volume(device, renderer).valid());
    CHECK(fog_record(device, renderer).flags == lighting::kFogFlagHasFog); // the analytic fog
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

TEST_CASE("fog that is removed leaves the black volume and a zeroed record",
          "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    const lighting::FogSettings settings{};
    SceneRenderer renderer(device, fog_desc());
    static_cast<void>(run_frame(device, renderer, fog_frame(&settings)));
    static_cast<void>(run_frame(device, renderer, fog_frame(&settings)));
    REQUIRE(fog_volume(device, renderer).valid());

    const auto& cleared = run_frame(device, renderer, fog_frame(nullptr));
    CHECK(cleared.dispatches == 0);
    CHECK_FALSE(fog_volume(device, renderer).valid());
    CHECK(fog_record(device, renderer).flags == 0);

    static_cast<void>(run_frame(device, renderer, fog_frame(&settings)));
    CHECK(fog_record(device, renderer).flags == lighting::kFogFlagHasFog);
}

TEST_CASE("a preview renderer has no fog", "[scene_renderer][fog]") {
    test::CountingDevice device;
    device.enable_frames(true);
    const lighting::FogSettings settings{};

    // Created without the atmosphere (as the editor's previews are): no fog pipeline at all,
    // whether or not its frame owns the environment.
    SceneRenderer preview(device, fog_desc(false));
    for (const bool owns_environment : {false, true}) {
        CAPTURE(owns_environment);
        FrameInput input = fog_frame(&settings);
        input.upload_environment = owns_environment;
        const auto& frame = run_frame(device, preview, input);
        CHECK(frame.dispatches == 0);
        CHECK_FALSE(preview.frame_stats().fog_active);
        CHECK(fog_record(device, preview).flags == 0);
        CHECK_FALSE(fog_volume(device, preview).valid());
    }
}

TEST_CASE("the fog history is dropped on a reset, an exposure or size change and a camera cut, not "
          "when the settings change",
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
    denser.volumetric_distance *= 0.5F;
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

    std::vector<float> jitters;
    glm::dvec3 drift{0.0};
    for (std::uint64_t frame = 0; frame < lighting::kFogJitterSequenceLength; ++frame) {
        FrameInput input = fog_frame(&settings);
        input.time_seconds = 10.0 * static_cast<double>(frame);
        const auto& recorded = run_frame(device, renderer, input);
        CAPTURE(frame);
        CHECK(renderer.frame_stats().fog_jitter == lighting::fog_frame_jitter(frame));
        CHECK(inject_float(recorded, 7) == renderer.frame_stats().fog_jitter);
        drift = lighting::fog_noise_drift_after(drift, settings, frame == 0 ? 0.0 : 10.0);
        const glm::vec3 offset(drift);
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
        for (const auto& batch : f.barrier_batches) {
            for (const rhi::BufferBarrier& barrier : batch.buffers) {
                if (barrier.before == State::ComputeWrite &&
                    barrier.after == State::ComputeShaderReadOnly) {
                    dispatches_before.push_back(batch.dispatches_before);
                }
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
        // After the culling dispatch and before the injection's: the cluster ranges and the light
        // indices.
        CHECK(barriers_into_compute_reads(frame) == std::vector<std::uint32_t>{1, 1});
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