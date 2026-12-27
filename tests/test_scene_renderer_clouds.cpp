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

#include "../engine/scene_renderer/src/features/sky_environment_feature.hpp"
#include "counting_device.hpp"
#include "frame_block.hpp"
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
    const auto found = std::ranges::find_if(binds, [](const test::GroupBind& bind) {
        return bind.sampled("shape").valid() && bind.sampled("scene_depth").valid();
    });
    REQUIRE(found != binds.end());
    return *found;
}

test::GroupBind history_bind(const Frame& frame) {
    const std::vector<test::GroupBind> binds = frame.pass_binds();
    const auto found = std::ranges::find_if(
        binds, [](const test::GroupBind& bind) { return bind.sampled("marched_color").valid(); });
    REQUIRE(found != binds.end());
    return *found;
}

gpu_layouts::CloudMarchPushConstants march_push(const Frame& frame) {
    const rhi::PipelineHandle pipeline = march_bind(frame).pipeline;
    const auto found = std::ranges::find_if(
        frame.push_constant_log, [&](const auto& pushed) { return pushed.first == pipeline; });
    REQUIRE(found != frame.push_constant_log.end());
    gpu_layouts::CloudMarchPushConstants push{};
    REQUIRE(found->second.size() == sizeof(push));
    std::memcpy(&push, found->second.data(), sizeof(push));
    return push;
}

lighting::CloudParams march_record(const test::CountingDevice& device, const Frame& frame) {
    return device.read_record<lighting::CloudParams>(march_bind(frame).range("clouds"));
}

bool post_draws_clouds(const Frame& frame) {
    return (last_push<gpu_layouts::PostPushConstants>(frame).fog_flags &
            gpu_layouts::kPostClouds) != 0;
}

// Without the noise and the map, which stay.
const std::vector<std::string> kMarchOnly{"Cloud shadows", "Cloud shadow blur", "Cloud march",
                                          "Cloud history"};

} // namespace

TEST_CASE("a frame with clouds marches them and the post pass draws them",
          "[scene_renderer][clouds]") {
    Fixture f;
    SceneRenderer renderer(f.device, cloud_desc());

    const Frame& first = f.run(renderer);
    CHECK(cloud_passes(first) == std::vector<std::string>{"Cloud noise", "Cloud map",
                                                          "Cloud shadows", "Cloud shadow blur",
                                                          "Cloud march", "Cloud history"});
    CHECK(renderer.frame_stats().clouds_active);
    CHECK(renderer.frame_stats().clouds_recorded);
    CHECK(post_draws_clouds(first));

    // The march reads what the frame made and the scene's depth; the history reads the
    // march, and the post pass the history.
    const test::GroupBind march = march_bind(first);
    const auto* map = f.device.sampled_image_desc(march.sampled("map"));
    REQUIRE(map != nullptr);
    CHECK(map->width == lighting::kCloudMapSize);
    CHECK(map->format == rhi::Format::R8G8B8A8_UNORM);
    const test::GroupBind post = first.pass_binds().back();
    CHECK(march.sampled("scene_depth") == post.sampled("scene_depth"));
    const test::GroupBind history = history_bind(first);
    CHECK(march.storage("color") == history.sampled("marched_color"));
    CHECK(march.storage("distance") == history.sampled("marched_distance"));
    CHECK(march.sampled("scene_depth") == history.sampled("scene_depth"));
    CHECK(history.storage("color") == post.sampled("cloud_color"));
    CHECK(history.storage("distance") == post.sampled("cloud_distance"));
    const auto push = march_push(first);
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
    CHECK(cloud_passes(changed) == std::vector<std::string>{"Cloud map", "Cloud shadows",
                                                            "Cloud shadow blur", "Cloud march",
                                                            "Cloud history"});
    CHECK(march_record(f.device, changed).coverage[1] == 0.5F);
}

TEST_CASE("the thin clouds add one lookup, and nothing where there are none",
          "[scene_renderer][clouds]") {
    Fixture f;
    SceneRenderer renderer(f.device, cloud_desc());
    const auto thin_width = [&](const Frame& frame) {
        const auto* image = f.device.sampled_image_desc(march_bind(frame).sampled("thin"));
        return image != nullptr ? image->width : 0U;
    };
    static_cast<void>(f.run(renderer));
    const Frame& without = f.run(renderer);
    CHECK(cloud_passes(without) == kMarchOnly);
    CHECK(march_record(f.device, without).thin_coverage == 0.0F);
    CHECK(thin_width(without) == 1); // the black image

    // Their pattern is made once, whatever the coverage.
    f.clouds.thin_coverage = 0.5F;
    const Frame& first = f.run(renderer);
    CHECK(cloud_passes(first) == std::vector<std::string>{"Cloud thin map", "Cloud shadows",
                                                          "Cloud shadow blur", "Cloud march",
                                                          "Cloud history"});
    CHECK(march_record(f.device, first).thin_coverage == 0.5F);
    f.clouds.thin_coverage = 0.8F;
    const Frame& changed = f.run(renderer);
    CHECK(cloud_passes(changed) == kMarchOnly);
    CHECK(thin_width(changed) == lighting::kCloudThinMapSize);

    // Alone in the sky they cast no shadow.
    f.clouds.low.coverage = 0.0F;
    const Frame& alone = f.run(renderer);
    CHECK(cloud_passes(alone) ==
          std::vector<std::string>{"Cloud map", "Cloud march", "Cloud history"});
    CHECK(post_draws_clouds(alone));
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

TEST_CASE("the clouds go on from the last frame until something cuts them off",
          "[scene_renderer][clouds]") {
    Fixture f;
    f.clouds.wind = {10.0F, 0.0F, 0.0F};
    SceneRenderer renderer(f.device, cloud_desc());
    const auto used = [&] {
        const Frame& frame = f.run(renderer);
        const auto push = last_push<gpu_layouts::CloudHistoryPushConstants>(frame);
        CHECK(((push.flags & gpu_layouts::kCloudHistoryUsable) != 0) ==
              renderer.frame_stats().cloud_history_used);
        return renderer.frame_stats().cloud_history_used;
    };
    const rhi::ImageHandle first = history_bind(f.run(renderer)).storage("color");
    CHECK_FALSE(renderer.frame_stats().cloud_history_used);

    // The next frame reads what the last one wrote, moved by the camera and against the wind.
    f.input.time_seconds = 0.5;
    f.input.camera.position.y += 2.0F;
    f.input.camera.target.y += 2.0F;
    const Frame& second = f.run(renderer);
    CHECK(renderer.frame_stats().cloud_history_used);
    CHECK(history_bind(second).sampled("previous_color") == first);
    CHECK_FALSE(history_bind(second).storage("color") == first);
    const auto push = last_push<gpu_layouts::CloudHistoryPushConstants>(second);
    CHECK(push.to_previous_origin[0] == Approx(-5.0F));
    CHECK(push.to_previous_origin[1] == Approx(2.0F));

    SECTION("a weather that changes the clouds keeps them") {
        f.clouds.low.coverage = 0.6F;
        f.clouds.density *= 1.1F;
        CHECK(used());
    }
    SECTION("a reset") {
        f.input.reset_fog_history = true;
        CHECK_FALSE(used());
        f.input.reset_fog_history = false;
        CHECK(used());
    }
    SECTION("a cut") {
        f.input.camera.position.x += lighting::kCloudHistoryCutDistance * 2.0F;
        f.input.camera.target.x += lighting::kCloudHistoryCutDistance * 2.0F;
        CHECK_FALSE(used());
        CHECK(used());
    }
    SECTION("another exposure") {
        f.input.ev100 += 1.0F;
        CHECK_FALSE(used());
        CHECK(used());
    }
    SECTION("another size, even with the same images") {
        f.input.render_width = 66;
        CHECK_FALSE(used());
        f.input.render_width = 128;
        CHECK_FALSE(used());
        CHECK(used());
    }
    SECTION("a frame without clouds") {
        f.input.clouds = nullptr;
        static_cast<void>(f.run(renderer));
        f.input.clouds = &f.clouds;
        CHECK_FALSE(used());
    }
}

TEST_CASE("below High one pixel of four is marched, each in its turn", "[scene_renderer][clouds]") {
    Fixture f;
    SceneRenderer renderer(f.device, cloud_desc());
    REQUIRE_FALSE(renderer.set_quality(quality_profile(QualityLevel::Low)).has_value());
    std::vector<std::uint32_t> patterns;
    std::vector<float> jitters;
    for (int i = 0; i < 8; ++i) {
        const Frame& frame = f.run(renderer);
        const auto push = march_push(frame);
        CHECK(push.quad == 2);
        CHECK(push.width == 17); // of the 33 x 16
        CHECK(push.height == 8);
        const auto history = last_push<gpu_layouts::CloudHistoryPushConstants>(frame);
        CHECK(history.width == 33);
        CHECK((history.flags & gpu_layouts::kCloudHistoryQuads) != 0);
        patterns.push_back(push.pattern);
        jitters.push_back(push.jitter);
    }
    CHECK(patterns == std::vector<std::uint32_t>{0, 1, 2, 3, 0, 1, 2, 3});
    // A pixel starts elsewhere each time that it is marched.
    CHECK(jitters[0] == jitters[3]);
    CHECK(jitters[0] != jitters[4]);
}

TEST_CASE("near the camera the fog's volume holds the clouds, and the march starts at its end",
          "[scene_renderer][clouds]") {
    Fixture f;
    lighting::FogSettings fog{.volumetric_distance = 100.0F};
    const auto place = [&](float height) {
        f.input.camera.position = {0.0F, height, 0.0F};
        f.input.camera.target = {0.0F, height, -1.0F};
    };
    const auto injects_clouds = [](const Frame& frame) {
        return (last_push<gpu_layouts::FogInjectPushConstants>(frame).flags &
                gpu_layouts::kFogInjectClouds) != 0;
    };
    const auto draws_near = [](const Frame& frame) {
        return (last_push<gpu_layouts::PostPushConstants>(frame).fog_flags &
                gpu_layouts::kPostNearClouds) != 0;
    };
    float end = 128.0F; // the volume's, without a fog
    SECTION("without a fog") {}
    SECTION("with one") {
        f.input.fog = &fog;
        end = 100.0F;
    }
    SceneRenderer renderer(f.device, cloud_desc());

    // On the ground they are out of reach: no volume for them.
    place(2.0F);
    static_cast<void>(f.run(renderer));
    const Frame& ground = f.run(renderer);
    CHECK(march_push(ground).start == 0.0F);
    CHECK_FALSE(draws_near(ground));
    CHECK(renderer.frame_stats().fog_volume_recorded == (f.input.fog != nullptr));
    CHECK(renderer.frame_stats().fog_active == (f.input.fog != nullptr));

    // Inside: once a frame has written the volume, the march leaves it the clouds before its end.
    place(1500.0F);
    static_cast<void>(f.run(renderer));
    const Frame& inside = f.run(renderer);
    CHECK(injects_clouds(inside));
    CHECK(march_push(inside).start == end);
    CHECK(draws_near(inside));
    CHECK(renderer.frame_stats().fog_volume_recorded);
    CHECK(renderer.frame_stats().fog_active == (f.input.fog != nullptr));
    // The next frames go on from this one.
    static_cast<void>(f.run(renderer));
    CHECK(renderer.frame_stats().cloud_history_used);
    CHECK(renderer.frame_stats().fog_history_used);

    // Clouds that an edit takes away leave nothing in the volume.
    f.input.clouds = nullptr;
    f.input.reset_fog_history = true;
    const Frame& clear = f.run(renderer);
    CHECK_FALSE(draws_near(clear));
    CHECK_FALSE(renderer.frame_stats().fog_history_used);
}

TEST_CASE("the march starts at the camera while no volume holds the near clouds",
          "[scene_renderer][clouds]") {
    Fixture f;
    f.input.camera.position = {0.0F, 1500.0F, 0.0F};
    f.input.camera.target = {0.0F, 1500.0F, -1.0F};
    SceneRenderer renderer(f.device, cloud_desc());
    CHECK(march_push(f.run(renderer)).start == 0.0F);
    // The start moves among clouds: the last frame has them twice, and does not count.
    CHECK(march_push(f.run(renderer)).start > 0.0F);
    CHECK_FALSE(renderer.frame_stats().cloud_history_used);
}

TEST_CASE("the clouds' shadows reach every pass that the sun lights", "[scene_renderer][clouds]") {
    Fixture f;
    SceneRenderer renderer(f.device, cloud_desc());
    const auto shadow = [&] {
        const test::FrameBlock block(f.device, renderer);
        return std::pair(block.values().sampled("cloud_shadow_map"),
                         f.device.read_record<lighting::CloudShadowParams>(
                             block.values().range("cloud_shadow")));
    };

    // The first frame makes the map, and the next ones read it.
    static_cast<void>(f.run(renderer));
    CHECK(shadow().second.flags == 0);
    static_cast<void>(f.run(renderer));
    const auto [map, record] = shadow();
    CHECK(record.flags == lighting::kCloudShadowReadable);
    REQUIRE(f.device.sampled_image_desc(map) != nullptr);
    CHECK(f.device.sampled_image_desc(map)->width == renderer.quality().clouds.shadow_size);

    SECTION("another level has a map of its own size") {
        REQUIRE_FALSE(renderer.set_quality(quality_profile(QualityLevel::Low)).has_value());
        static_cast<void>(f.run(renderer));
        CHECK(shadow().second.flags == 0);
        static_cast<void>(f.run(renderer));
        CHECK(f.device.sampled_image_desc(shadow().first)->width ==
              quality_profile(QualityLevel::Low).clouds.shadow_size);
    }
    SECTION("no clouds, no shadow") {
        f.input.clouds = nullptr;
        CHECK(cloud_passes(f.run(renderer)).empty());
        CHECK(shadow().second.flags == 0);
        CHECK_FALSE(shadow().first == map);
    }
}

TEST_CASE("the clouds light the scene through the sky's environment", "[scene_renderer][clouds]") {
    Fixture f;
    f.clouds.wind = {10.0F, 0.0F, 0.0F};
    SceneRenderer renderer(f.device, cloud_desc());
    REQUIRE_FALSE(renderer.set_quality(quality_profile(QualityLevel::High)).has_value());
    const std::uint32_t rest = renderer.quality().clouds.sky_light_rest;
    // A frame's passes for the sky's light, and what then lights the scene and its clouds.
    struct Light {
        bool clouds_drawn = false; // into the source cube: a build starts
        bool faded = false;
        rhi::ImageHandle cube{};
        rhi::BufferHandle diffuse{};
        rhi::BufferHandle clear{};
    };
    const auto run = [&] {
        const Frame& frame = f.run(renderer);
        const auto ran = [&](std::string_view name) {
            return std::ranges::any_of(frame.timings,
                                       [&](const auto& pass) { return pass.name == name; });
        };
        const test::FrameBlock block(f.device, renderer);
        CHECK(ran("Sky cube clouds") == ran("Clear sky diffuse"));
        return Light{.clouds_drawn = ran("Sky cube clouds"),
                     .faded = ran("Sky light fade"),
                     .cube = block.image("environment_specular"),
                     .diffuse = block.values().range("environment_diffuse").buffer,
                     .clear = block.values().range("clear_sky_diffuse").buffer};
    };

    // The first build waits for the sky and for the images of the clouds, and is shown at once.
    CHECK_FALSE(run().clouds_drawn);
    const Light first = run();
    CHECK(first.clouds_drawn);
    CHECK(first.faded);
    CHECK(first.cube.valid());
    CHECK(first.clear != first.diffuse); // the clouds are not lit by themselves

    SECTION("still clouds are built once") {
        for (int i = 0; i < 40; ++i) {
            const Light light = run();
            CHECK_FALSE(light.clouds_drawn);
            CHECK_FALSE(light.faded);
        }
    }
    SECTION("moving ones again and again, and the light goes evenly from one to the next") {
        std::vector<int> builds;
        int faded = 0;
        for (int i = 0; i < 40; ++i) {
            f.input.time_seconds += 0.016;
            const Light light = run();
            if (light.clouds_drawn) {
                builds.push_back(i);
            }
            faded += light.faded ? 1 : 0;
            // Always the same environment, whose contents move.
            CHECK(light.cube == first.cube);
            CHECK(light.diffuse == first.diffuse);
        }
        REQUIRE(builds.size() >= 3);
        for (std::size_t i = 1; i < builds.size(); ++i) {
            CHECK(builds[i] - builds[i - 1] == static_cast<int>(kSkyEnvironmentSteps + rest));
        }
        // From the end of the first rebuild on, in every frame.
        CHECK(faded == 40 - builds[0] - static_cast<int>(kSkyEnvironmentSteps));
    }
    SECTION("a weather that changes all the time keeps the same rest") {
        f.clouds.wind = {};
        std::vector<int> builds;
        for (int i = 0; i < 40; ++i) {
            f.clouds.low.coverage += 0.005F;
            if (run().clouds_drawn) {
                builds.push_back(i);
            }
        }
        REQUIRE(builds.size() >= 3);
        for (std::size_t i = 1; i < builds.size(); ++i) {
            CHECK(builds[i] - builds[i - 1] == static_cast<int>(kSkyEnvironmentSteps + rest));
        }
    }
    SECTION("edited clouds and a moved camera too") {
        f.clouds.low.coverage = 0.9F;
        f.input.reset_fog_history = true;
        CHECK(run().clouds_drawn); // at once, with the old map
        f.input.reset_fog_history = false;
        int builds = 0;
        for (std::uint32_t i = 0; i < 3 * kSkyEnvironmentSteps; ++i) {
            builds += run().clouds_drawn ? 1 : 0;
        }
        CHECK(builds == 1); // with the new one
        f.input.camera.position.y += 5.0F;
        f.input.camera.target.y += 5.0F;
        for (std::uint32_t i = 0; i <= rest; ++i) {
            builds += run().clouds_drawn ? 1 : 0;
        }
        CHECK(builds == 2);
    }
    SECTION("without clouds the clear sky lights the scene itself") {
        f.input.clouds = nullptr;
        for (std::uint32_t i = 0; i <= kSkyEnvironmentSteps; ++i) {
            CHECK_FALSE(run().clouds_drawn);
        }
        const Light light = run();
        CHECK_FALSE(light.faded);
        CHECK(light.cube != first.cube);
        CHECK(light.clear == light.diffuse);
    }
    SECTION("a sky that goes while its light still moves") { // KI-0031
        for (int i = 0; i < 30; ++i) {
            f.input.time_seconds += 0.016;
            (void)run();
        }
        REQUIRE(run().faded);
        f.input.atmosphere = nullptr;
        for (int i = 0; i < 3; ++i) {
            const Light none = run();
            CHECK_FALSE(none.clouds_drawn);
            CHECK_FALSE(none.faded);
            CHECK(none.cube != first.cube);
        }
        // Back, the kept light goes on from where it was.
        f.input.atmosphere = &f.sky;
        const Light back = run();
        CHECK(back.faded);
        CHECK(back.cube == first.cube);
        CHECK(renderer.frame_stats().sky_environment_active);
    }
    SECTION("clouds that go before their build ran") {
        f.clouds.low.coverage = 0.9F;
        f.input.reset_fog_history = true;
        renderer.begin_frame(f.input);
        f.input.clouds = nullptr;
        CHECK_FALSE(run().clouds_drawn);
        CHECK(renderer.frame_stats().sky_environment_active);
    }
}
