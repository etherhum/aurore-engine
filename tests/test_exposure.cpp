// 0055:T004 (spec R5): the exposure that follows the brightness of the image: where it goes, how
// fast, what does not move it, and which frames measure, start at once or lose their histories.
#include <aurore/core/light_units.hpp>
#include <aurore/scene_renderer/exposure_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>

#include "frame_block.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

constexpr double kFrame = 1.0 / 60.0;

// The luminance (cd/m2) that EV100 `ev100` suits, with the meter's constant of 12.5.
float suits(float ev100) {
    return std::exp2(ev100) * 0.125F;
}

struct Patch {
    float luminance = 0.0F; // cd/m2
    std::uint32_t pixels = 0;
};

// The EV100 after a frame that shows `patches`, written in the exposure `ev100`.
float next_exposure(const ExposureParams& params, float ev100, std::span<const Patch> patches) {
    std::array<std::uint32_t, gpu_layouts::kExposureBins> histogram{};
    for (const Patch& patch : patches) {
        const float bin = exposure_bin(params, ev100_offset(ev100),
                                       patch.luminance * core::exposure_from_ev100(ev100));
        const auto below = static_cast<std::size_t>(bin);
        const auto above = static_cast<std::uint32_t>((bin - std::floor(bin)) * 256.0F);
        histogram.at(below) += patch.pixels * (256U - above);
        histogram.at(std::min(below + 1, histogram.size() - 1)) += patch.pixels * above;
    }
    return exposure_after(params, ev100_offset(ev100), exposure_mean_bin(histogram)) +
           core::kDefaultEv100;
}

// The seconds until it is within a tenth of an EV of `target`; every step must go towards it.
float seconds_to(const AdaptiveExposure& settings, float from, float target, float luminance) {
    const ExposureParams params = make_exposure_params(settings, kFrame, false);
    const std::array<Patch, 1> image{{{.luminance = luminance, .pixels = 1000}}};
    float ev100 = from;
    int frames = 0;
    for (; std::abs(ev100 - target) > 0.1F && frames < 6000; ++frames) {
        const float next = next_exposure(params, ev100, image);
        CHECK(std::abs(next - target) < std::abs(ev100 - target));
        CHECK((next - target) * (from - target) >= -1e-3F); // not past it
        ev100 = next;
    }
    return static_cast<float>(frames * kFrame);
}

struct AdaptingScene {
    test::CountingDevice device;
    SceneRenderer renderer;
    test::ViewGraph view;
    lighting::AtmosphereSettings air;
    lighting::FogSettings fog;
    FrameInput input;

    static SceneRendererDesc renderer_desc() {
        SceneRendererDesc made;
        made.color_format = rhi::Format::R8G8B8A8_SRGB;
        made.light_culling = false;
        return made;
    }

    AdaptingScene() : renderer(device, renderer_desc()), view(device) {
        device.enable_frames(true);
        input.camera.aspect = 1.0F;
        input.render_width = 64;
        input.render_height = 64;
        input.atmosphere = &air;
        input.fog = &fog;
        input.adaptive_exposure = AdaptiveExposure{};
    }

    // Records a frame; whether it has a pass of this name.
    bool frame(std::string_view pass = "Exposure") {
        input.time_seconds += kFrame;
        renderer.begin_frame(input);
        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) { view.record(renderer, cmd); }));
        return std::ranges::any_of(
            device.last_frame().timings,
            [&](const rhi::GpuPassTiming& timing) { return timing.name == pass; });
    }
    [[nodiscard]] rhi::BufferRange exposure() {
        return test::FrameBlock(device, renderer).values().range("exposure");
    }
};

} // namespace

TEST_CASE("the exposure settles at the brightness of the image in the set time",
          "[scene_renderer][exposure]") {
    const AdaptiveExposure settings{.brighten_speed = 2.0F, .darken_speed = 4.0F};
    // Eight stops: 7.5 at the set speed, then half a stop that falls to a tenth, with a time
    // constant of half a stop at that speed.
    CHECK(seconds_to(settings, 14.0F, 6.0F, suits(6.0F)) == Approx(4.15F).margin(0.05F));
    CHECK(seconds_to(settings, 6.0F, 14.0F, suits(14.0F)) == Approx(2.08F).margin(0.05F));
    // Not beyond the limits.
    CHECK(seconds_to(settings, 14.0F, -4.0F, suits(-12.0F)) < 12.0F);
    CHECK(seconds_to(settings, 6.0F, 16.0F, suits(20.0F)) < 5.0F);
}

TEST_CASE("the target does not depend on the exposure on the way there",
          "[scene_renderer][exposure]") {
    const ExposureParams at_once = make_exposure_params({.compensation = 1.0F}, 0.0, true);
    const std::array<Patch, 3> image{{{.luminance = 3.0F, .pixels = 400},
                                      {.luminance = 40.0F, .pixels = 300},
                                      {.luminance = 700.0F, .pixels = 300}}};
    const float target = next_exposure(at_once, 5.0F, image);
    for (const float ev100 : {-4.0F, 2.0F, 9.0F, 16.0F}) {
        CHECK(next_exposure(at_once, ev100, image) == Approx(target).margin(0.02F));
    }
    // One stop of compensation is one stop brighter.
    const ExposureParams plain = make_exposure_params({}, 0.0, true);
    CHECK(next_exposure(plain, 5.0F, image) == Approx(target + 1.0F).margin(0.02F));
}

TEST_CASE("the sun in the image or a lamp at night does not move the exposure",
          "[scene_renderer][exposure]") {
    const ExposureParams at_once = make_exposure_params({}, 0.0, true);
    const std::array<Patch, 1> plain{{{.luminance = 100.0F, .pixels = 10000}}};
    const std::array<Patch, 2> with_sun{
        {{.luminance = 100.0F, .pixels = 9900}, {.luminance = 1e9F, .pixels = 100}}};
    CHECK(next_exposure(at_once, 9.0F, with_sun) ==
          Approx(next_exposure(at_once, 9.0F, plain)).margin(0.01F));
}

TEST_CASE("the first frame after a cut is written near what its light asks for",
          "[scene_renderer][exposure]") {
    CHECK(opening_ev100({}, 100000.0F) == Approx(15.6F).margin(0.1F)); // the noon sun
    CHECK(opening_ev100({}, 0.25F) == Approx(-3.0F).margin(0.1F));     // the full moon
    CHECK(opening_ev100({}, 0.0F) == -4.0F);
    CHECK(opening_ev100({.max_ev100 = 10.0F}, 100000.0F) == 10.0F);
    CHECK(std::isfinite(opening_ev100({}, std::nanf(""))));

    AdaptingScene scene;
    const auto written_in = [&] {
        (void)scene.frame();
        const rhi::BufferRange exposure = scene.exposure();
        const rhi::BufferHandle records =
            test::FrameBlock(scene.device, scene.renderer).values().range("environment").buffer;
        return exposure.buffer == records
                   ? test::FrameBlock(scene.device, scene.renderer).exposure().ev100_offset + 15.0F
                   : std::numeric_limits<float>::infinity(); // the GPU's
    };
    lighting::LightData sun{};
    sun.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    sun.position_or_direction[1] = -1.0F;
    sun.color[0] = sun.color[1] = sun.color[2] = 1.0F;
    sun.intensity = 100000.0F;
    scene.input.lights = std::span(&sun, 1);
    CHECK(written_in() > 14.0F);
    CHECK(std::isinf(written_in()));
    sun.intensity = 0.25F;
    scene.input.reset_fog_history = true;
    CHECK(written_in() < -2.0F);
    scene.input.reset_fog_history = false;
    CHECK(std::isinf(written_in()));
}

TEST_CASE("an image without light of the scene, or a hitch, moves the exposure little",
          "[scene_renderer][exposure]") {
    const ExposureParams params = make_exposure_params({}, kFrame, false);
    CHECK(next_exposure(params, 9.0F, {}) == 9.0F);
    // Ten seconds between two frames count as a tenth of one.
    CHECK(make_exposure_params({}, 10.0, false).darken == Approx(0.4F));
    CHECK(make_exposure_params({}, -10.0, false).darken == 0.0F);
    CHECK(make_exposure_params({}, std::nan(""), false).darken == 0.0F);
    // Settings that make no sense give a usable record.
    const ExposureParams odd =
        make_exposure_params({.min_ev100 = 12.0F,
                              .max_ev100 = 3.0F,
                              .compensation = std::numeric_limits<float>::infinity(),
                              .brighten_speed = -1.0F,
                              .darken_speed = std::nanf("")},
                             kFrame, false);
    CHECK(odd.lowest == odd.highest);
    CHECK(odd.compensation == 0.0F);
    CHECK(odd.brighten == 0.0F);
    CHECK(odd.darken > 0.0F);
    CHECK(std::isfinite(odd.bins_per_ev));
}

TEST_CASE("a frame that adapts hands its exposure to the next one", "[scene_renderer][exposure]") {
    AdaptingScene scene;
    scene.input.ev100 = 12.0F;
    CHECK(scene.frame());
    CHECK(scene.renderer.frame_stats().exposure_adapts);
    // The first frame is written in the scene's own exposure, the others in one from the GPU.
    CHECK(test::FrameBlock(scene.device, scene.renderer).exposure().ev100_offset == -3.0F);
    const rhi::BufferHandle records =
        test::FrameBlock(scene.device, scene.renderer).values().range("environment").buffer;
    CHECK(scene.frame());
    const rhi::BufferHandle second = scene.exposure().buffer;
    CHECK(second != records);
    CHECK(scene.frame());
    const rhi::BufferHandle third = scene.exposure().buffer;
    CHECK(third != records);
    CHECK(third != second);
    CHECK(scene.frame());
    CHECK(scene.exposure().buffer == second);

    // A fixed exposure measures nothing and is its own.
    scene.input.adaptive_exposure.reset();
    CHECK_FALSE(scene.frame());
    CHECK_FALSE(scene.renderer.frame_stats().exposure_adapts);
    CHECK(scene.exposure().buffer == records);
    CHECK(test::FrameBlock(scene.device, scene.renderer).exposure().change == 1.0F);
}

TEST_CASE("the fog keeps its history while the exposure adapts, and drops it when that is lost",
          "[scene_renderer][exposure][fog]") {
    AdaptingScene scene;
    const auto keeps = [&] {
        (void)scene.frame();
        return scene.renderer.frame_stats().fog_history_used;
    };
    for (int i = 0; i < 12; ++i) {
        (void)scene.frame();
    }
    CHECK(keeps());
    // What the scene's fixed exposure is does not matter now.
    scene.input.ev100 = 3.0F;
    CHECK(keeps());
    // A cut loses the history for the frames in which the exposure may be far off.
    scene.input.reset_fog_history = true;
    CHECK_FALSE(keeps());
    scene.input.reset_fog_history = false;
    CHECK_FALSE(keeps());
    CHECK_FALSE(keeps());
    CHECK(keeps());
    // Nothing says how the exposure of the GPU compares with a fixed one.
    scene.input.adaptive_exposure.reset();
    CHECK_FALSE(keeps());
    CHECK(keeps());
}
