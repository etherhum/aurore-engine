// 0052:T003 (ADR-0055): the scene renderer's clouds on the recording device: which passes a frame
// records, what the march and the post pass read, and when there are no clouds.
#include <aurore/gpu_layouts/clouds.hpp>
#include <aurore/gpu_layouts/frame.hpp>
#include <aurore/lighting/clouds.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "counting_device.hpp"
#include "log_capture.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

using State = rhi::ResourceState;
using Frame = test::CountingDevice::FrameCommandList;

SceneRendererDesc cloud_desc(bool atmosphere = true) {
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    desc.light_culling = false;
    desc.atmosphere = atmosphere;
    return desc;
}

struct Fixture {
    test::CountingDevice device;
    lighting::AtmosphereSettings sky{};
    lighting::CloudSettings clouds{};
    FrameInput input;

    Fixture() {
        device.enable_frames(true);
        input.camera.aspect = 2.0F;
        input.render_width = 65; // odd: the half-resolution images round up
        input.render_height = 32;
        input.atmosphere = &sky;
        input.clouds = &clouds;
    }

    const Frame& run(SceneRenderer& renderer, const ViewDesc& view = {}) {
        test::ViewGraph graph(device, input.render_width, input.render_height);
        renderer.begin_frame(input);
        REQUIRE(
            device.render_frame([&](rhi::CommandList& cmd) { graph.record(renderer, cmd, view); }));
        return device.last_frame();
    }
};

std::vector<std::string> cloud_passes(const Frame& frame) {
    std::vector<std::string> names;
    for (const rhi::GpuPassTiming& timing : frame.timings) {
        if (timing.name.starts_with("Cloud")) {
            names.push_back(timing.name);
        }
    }
    return names;
}

// The last value pushed of a type that no other pass of the frame has the size of.
template <typename Push> Push last_push(const Frame& frame) {
    for (auto it = frame.push_constant_log.rbegin(); it != frame.push_constant_log.rend(); ++it) {
        if (it->second.size() == sizeof(Push)) {
            Push push{};
            std::memcpy(&push, it->second.data(), sizeof(Push));
            return push;
        }
    }
    FAIL("no such push constants");
    return {};
}

test::GroupBind march_bind(const Frame& frame) {
    const std::vector<test::GroupBind> binds = frame.pass_binds();
    const auto found = std::ranges::find_if(
        binds, [](const test::GroupBind& bind) { return bind.sampled("shape").valid(); });
    REQUIRE(found != binds.end());
    return *found;
}

lighting::CloudParams march_record(const test::CountingDevice& device, const Frame& frame) {
    return device.read_record<lighting::CloudParams>(march_bind(frame).range("clouds"));
}

bool post_draws_clouds(const Frame& frame) {
    return (last_push<gpu_layouts::PostPushConstants>(frame).fog_flags &
            gpu_layouts::kPostClouds) != 0;
}

const std::vector<std::string> kMarchOnly{"Cloud march"};

} // namespace

TEST_CASE("a frame with clouds marches them and the post pass draws them",
          "[scene_renderer][clouds]") {
    Fixture f;
    SceneRenderer renderer(f.device, cloud_desc());

    const Frame& first = f.run(renderer);
    CHECK(cloud_passes(first) ==
          std::vector<std::string>{"Cloud noise", "Cloud map", "Cloud march"});
    CHECK(renderer.frame_stats().clouds_active);
    CHECK(renderer.frame_stats().clouds_recorded);
    CHECK(post_draws_clouds(first));

    // The march reads what the frame made and the scene's depth; the post pass reads the march.
    const test::GroupBind march = march_bind(first);
    const auto* map = f.device.sampled_image_desc(march.sampled("map"));
    REQUIRE(map != nullptr);
    CHECK(map->width == lighting::kCloudMapSize);
    CHECK(map->format == rhi::Format::R8G8B8A8_UNORM);
    const test::GroupBind post = first.pass_binds().back();
    CHECK(march.sampled("scene_depth") == post.sampled("scene_depth"));
    CHECK(march.storage("color") == post.sampled("cloud_color"));
    CHECK(march.storage("distance") == post.sampled("cloud_distance"));
    const auto push = last_push<gpu_layouts::CloudMarchPushConstants>(first);
    CHECK(push.width == 33);
    CHECK(push.height == 16);
    CHECK(push.scene_width == 65);
    // The depth terms give back the two planes of the camera.
    CHECK(push.depth_scale / (1.0F + push.depth_offset) ==
          Approx(f.input.camera.near_plane).epsilon(1e-4));
    CHECK(push.depth_scale / push.depth_offset == Approx(f.input.camera.far_plane).epsilon(1e-4));

    // The images stay, and nothing makes them again until the coverage changes.
    CHECK(cloud_passes(f.run(renderer)) == kMarchOnly);
    f.clouds.low.kind = 1.0F;
    f.clouds.density = 0.1F;
    CHECK(cloud_passes(f.run(renderer)) == kMarchOnly);
    f.clouds.high.coverage = 0.5F;
    const Frame& changed = f.run(renderer);
    CHECK(cloud_passes(changed) == std::vector<std::string>{"Cloud map", "Cloud march"});
    CHECK(march_record(f.device, changed).coverage[1] == 0.5F);
}

TEST_CASE("a frame without clouds, or without the sky they need, records none",
          "[scene_renderer][clouds]") {
    Fixture f;
    ViewDesc view;
    bool atmosphere = true;
    SECTION("no clouds") {
        f.input.clouds = nullptr;
    }
    SECTION("no sky") {
        f.input.atmosphere = nullptr;
    }
    SECTION("no coverage") {
        f.clouds.low.coverage = 0.0F;
    }
    SECTION("a bad value") {
        f.clouds.low.thickness = -1.0F;
    }
    SECTION("the light heatmap") {
        f.input.debug_heatmap = true;
    }
    SECTION("the unlit view") {
        view.prepasses = false;
    }
    SECTION("a preview renderer") {
        atmosphere = false;
    }
    SceneRenderer renderer(f.device, cloud_desc(atmosphere));
    const Frame& frame = f.run(renderer, view);
    CHECK(cloud_passes(frame).empty());
    CHECK_FALSE(renderer.frame_stats().clouds_recorded);
    CHECK_FALSE(post_draws_clouds(frame));
    // Its post pass names the black image.
    const auto* black =
        f.device.sampled_image_desc(frame.pass_binds().back().sampled("cloud_color"));
    REQUIRE(black != nullptr);
    CHECK(black->width == 1);
}

TEST_CASE("the clouds move by the wind of each frame", "[scene_renderer][clouds]") {
    Fixture f;
    SceneRenderer renderer(f.device, cloud_desc());
    const auto drift_at = [&](double seconds, float wind) {
        f.input.time_seconds = seconds;
        f.clouds.wind = {wind, 0.0F, 0.0F};
        return march_record(f.device, f.run(renderer)).drift[0];
    };
    CHECK(drift_at(10.0, 5.0F) == Approx(50.0F));
    CHECK(drift_at(12.0, 5.0F) == Approx(60.0F));
    CHECK(drift_at(12.0, 20.0F) == Approx(60.0F)); // no jump
    CHECK(drift_at(13.0, 20.0F) == Approx(80.0F));
    CHECK(drift_at(3.0, 20.0F) == Approx(80.0F)); // the clock was set back
    CHECK(drift_at(4.0, 20.0F) == Approx(100.0F));
}

TEST_CASE("images that the device refuses leave the sky empty and are reported once",
          "[scene_renderer][clouds]") {
    Fixture f;
    SceneRenderer renderer(f.device, cloud_desc());
    f.input.clouds = nullptr;
    // The sky makes its own images over its first frames.
    std::size_t made = 0;
    while (std::exchange(made, f.device.sampled_images_created()) != made) {
        static_cast<void>(f.run(renderer));
    }
    f.input.clouds = &f.clouds;
    const test::LogCapture log("SceneRenderer");
    f.device.fail_sampled_image_at(2);
    const std::size_t images = f.device.live_sampled_images();
    CHECK(cloud_passes(f.run(renderer)).empty());
    CHECK(cloud_passes(f.run(renderer)).empty());
    CHECK_FALSE(renderer.frame_stats().clouds_active);
    CHECK(f.device.live_sampled_images() == images);
    CHECK(log.count("cloud") == 1);
}
