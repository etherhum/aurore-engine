// 0055:T003 (spec R4 and R6): shadow maps that keep still under a turning light, when the light of
// the sky is built again under a clock and how it changes, and the histories that an hour that
// jumps or the first light of the sky ends (KI-0034).
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/night_sky.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shadows/cascade_math.hpp>
#include <aurore/world/time_of_day.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <glm/geometric.hpp>
#include <span>
#include <string>

#include "../engine/scene_renderer/src/features/sky_environment_feature.hpp"
#include "frame_block.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;

namespace {

using Holds = std::array<shadows::CascadeHold, shadows::kCascadeCount>;

core::Camera far_camera() {
    core::Camera camera;
    camera.position = {120.0F, 4.0F, -80.0F};
    camera.target = {110.0F, 2.0F, -70.0F};
    camera.near_plane = 0.1F;
    camera.far_plane = 200.0F;
    camera.aspect = 16.0F / 9.0F;
    return camera;
}

// Where a cascade's map has `point`, in texels.
glm::vec2 texel_of(const shadows::ShadowCascadeData& cascade, const core::Vec3& point) {
    core::Mat4 matrix{1.0F};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            matrix[column][row] = cascade.view_projection[column * 4 + row];
        }
    }
    return glm::vec2(matrix * glm::vec4(point, 1.0F)) * 0.5F / cascade.texel_uv_size;
}

lighting::LightData sun_at(const core::Vec3& to_sun) {
    lighting::LightData sun{};
    sun.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    for (int c = 0; c < 3; ++c) {
        sun.position_or_direction[c] = -to_sun[c];
        sun.color[c] = 1.0F;
    }
    sun.intensity = 100000.0F;
    return sun;
}

lighting::AtmosphereParams sky_at(const world::TimeOfDay& time, double hour) {
    const lighting::LightData sun = sun_at(world::direction_to_sun(time, hour));
    LightSet lights = prepare_lights(std::span(&sun, 1));
    const lighting::NightSky night{.to_moon = world::direction_to_moon(time, hour)};
    lighting::AtmosphereParams air = lighting::make_atmosphere_params({});
    (void)couple_sun_to_atmosphere(lights, air, {0.0F, 2.0F, 0.0F}, &night);
    return air;
}

constexpr double kHoursPerDegree = 24.0 / 360.0;

// A foggy scene with a clock.
struct ClockScene {
    test::CountingDevice device;
    SceneRenderer renderer;
    world::TimeOfDay time;
    lighting::AtmosphereSettings air;
    lighting::FogSettings fog;
    lighting::LightData sun{};
    lighting::NightSky night{};
    FrameInput input;

    static SceneRendererDesc renderer_desc() {
        SceneRendererDesc made;
        made.color_format = rhi::Format::R8G8B8A8_SRGB;
        made.light_culling = false;
        made.atmosphere = true;
        return made;
    }

    ClockScene() : renderer(device, renderer_desc()) {
        device.enable_frames(true);
        input.camera.aspect = 1.0F;
        input.render_width = 64;
        input.render_height = 64;
        input.atmosphere = &air;
        input.fog = &fog;
        input.night = &night;
    }

    // One frame at `hour`: how many of its passes have a name that starts with `prefix`, or without
    // one how many work on the light of the sky.
    std::size_t frame(double hour, const std::string& prefix = {}) {
        sun = sun_at(world::direction_to_sun(time, hour));
        night.to_moon = world::direction_to_moon(time, hour);
        input.lights = std::span(&sun, 1);
        renderer.begin_frame(input);
        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
            test::ViewGraph(device).record_prepasses(renderer, cmd);
        }));
        return static_cast<std::size_t>(
            std::ranges::count_if(device.last_frame().timings, [&](const rhi::GpuPassTiming& pass) {
                return prefix.empty() ? pass.name.starts_with("Sky cube") ||
                                            pass.name.starts_with("Sky specular") ||
                                            pass.name.starts_with("Sky light")
                                      : pass.name.starts_with(prefix);
            }));
    }
};

} // namespace

TEST_CASE("a turning light does not make the shadow maps slip", "[scene_renderer][shadows]") {
    const core::Camera camera = far_camera();
    const core::Vec3 ground{112.0F, 0.0F, -72.0F};
    const world::TimeOfDay time{};
    // The largest step of the ground in the first cascade's map while the camera rests.
    const auto largest_step = [&](bool held) {
        Holds holds{};
        float largest = 0.0F;
        glm::vec2 before{0.0F};
        for (int step = 0; step < 400; ++step) {
            // A day of an hour, sixty times a second.
            const double hour = 14.0 + static_cast<double>(step) * 24.0 / (3600.0 * 60.0);
            const auto cascades =
                fit_shadow_cascades(camera, -world::direction_to_sun(time, hour), 200.0F, {},
                                    held ? std::span(holds) : std::span<shadows::CascadeHold>{});
            const glm::vec2 now = texel_of(cascades[0], ground);
            if (step > 0) {
                largest = std::max(largest, glm::length(now - before));
            }
            before = now;
        }
        return largest;
    };
    CHECK(largest_step(false) > 0.5F); // a texel at once
    CHECK(largest_step(true) < 0.05F);
}

TEST_CASE("held shadow maps still cover the view and keep their texels under a moving camera",
          "[scene_renderer][shadows]") {
    core::Camera camera = far_camera();
    const core::Vec3 ground{112.0F, 0.0F, -72.0F};
    Holds holds{};
    const core::Vec3 light = core::normalize(core::Vec3{-0.4F, -0.7F, 0.2F});
    const auto first = fit_shadow_cascades(camera, light, 200.0F, {}, holds);
    // The first frame has the maps of a light that stands still.
    const auto still = fit_shadow_cascades(camera, light, 200.0F);
    CHECK(std::ranges::equal(first[0].view_projection, still[0].view_projection));
    const glm::vec2 start = texel_of(first[0], ground);
    for (int step = 1; step <= 50; ++step) {
        camera.position.x += 0.037F;
        camera.target.x += 0.037F;
        const auto cascades = fit_shadow_cascades(camera, light, 200.0F, {}, holds);
        const glm::vec2 moved = texel_of(cascades[0], ground) - start;
        CHECK(std::abs(moved.x - std::round(moved.x)) < 0.05F);
        CHECK(std::abs(moved.y - std::round(moved.y)) < 0.05F);
        const auto corners = shadows::compute_frustum_corners(camera, camera.near_plane,
                                                              cascades[0].far_split_depth);
        const float half = 0.5F / cascades[0].texel_uv_size;
        for (const core::Vec3& corner : corners) {
            const glm::vec2 texel = texel_of(cascades[0], corner);
            CHECK(std::abs(texel.x) <= half + 1.0F);
            CHECK(std::abs(texel.y) <= half + 1.0F);
        }
    }
}

TEST_CASE("held shadow maps do not turn over when the sun passes the zenith",
          "[scene_renderer][shadows]") {
    const world::TimeOfDay time{.noon_elevation_degrees = 90.0F};
    Holds holds{};
    core::Vec3 before{0.0F};
    for (int step = 0; step <= 200; ++step) {
        const double hour = 11.0 + static_cast<double>(step) * 0.01;
        (void)fit_shadow_cascades(far_camera(), -world::direction_to_sun(time, hour), 200.0F, {},
                                  holds);
        if (step > 0) {
            CHECK(core::dot(before, holds[0].right) > 0.999F);
        }
        before = holds[0].right;
    }
}

TEST_CASE("under a clock the light of the sky may be a tenth of a degree old",
          "[scene_renderer][night]") {
    const world::TimeOfDay time{};
    for (const double hour : {12.0, 18.2, 23.0}) { // by day, at dusk and with the moon's key light
        CAPTURE(hour);
        const lighting::AtmosphereParams built = sky_at(time, hour);
        CHECK(similar_sky_lighting(built, sky_at(time, hour + 0.09 * kHoursPerDegree)));
        CHECK_FALSE(similar_sky_lighting(built, sky_at(time, hour + 0.12 * kHoursPerDegree)));
        CHECK_FALSE(sun_jumped(built, sky_at(time, hour + 1.9 * kHoursPerDegree)));
        CHECK(sun_jumped(built, sky_at(time, hour + 2.1 * kHoursPerDegree)));
        lighting::AtmosphereParams hazy = built;
        hazy.mie_exp_scale *= 2.0F;
        CHECK_FALSE(similar_sky_lighting(built, hazy));
    }
    // The key light goes from the sun to the moon and is the same sky.
    const lighting::AtmosphereParams sun_key = sky_at(time, 18.0);
    CHECK_FALSE(sun_jumped(sun_key, sky_at(time, 18.05)));

    // Without a clock every change counts, as before.
    lighting::AtmosphereParams still = lighting::make_atmosphere_params({});
    still.sun_direction[1] = 1.0F;
    lighting::AtmosphereParams turned = still;
    turned.sun_direction[0] = 0.0001F;
    CHECK_FALSE(similar_sky_lighting(still, turned));
    CHECK_FALSE(sun_jumped(still, turned));
}

TEST_CASE("the light of a sky with a clock fades from one build to the next",
          "[scene_renderer][night][sky_environment]") {
    ClockScene scene;
    const FrameStats& stats = scene.renderer.frame_stats();
    (void)scene.frame(12.0);
    CHECK(scene.frame(12.0, "Sky light fade") == 1); // the first light, at once
    CHECK(stats.sky_environment_active);
    CHECK(scene.frame(12.0) == 0); // the hour stands still: nothing to do

    // A slow day: nothing until the sun has turned far enough.
    const double small = 0.02 * kHoursPerDegree;
    double hour = 12.0;
    std::size_t idle = 0;
    while (scene.frame(hour += small) == 0) {
        ++idle;
        REQUIRE(idle < 20);
    }
    CHECK(idle >= 4);
    // It is built a step a frame, then the light goes to it in every frame.
    const rhi::ImageHandle shown =
        test::FrameBlock(scene.device, scene.renderer).image("environment_specular");
    for (std::uint32_t step = 1; step < kSkyEnvironmentSteps; ++step) {
        CHECK(scene.frame(hour += small, "Sky light fade") == 0);
    }
    CHECK(scene.frame(hour += small, "Sky light fade") == 1);
    CHECK(stats.sky_environment_rebuilt);
    for (int frame = 0; frame < 3 * static_cast<int>(kSkyEnvironmentSteps); ++frame) {
        CHECK(scene.frame(hour += small, "Sky light fade") == 1);
        CHECK(test::FrameBlock(scene.device, scene.renderer).image("environment_specular") ==
              shown);
    }
}

TEST_CASE("an hour that jumps shows its light at once and ends the histories",
          "[scene_renderer][night][sky_environment][fog]") {
    ClockScene scene;
    const FrameStats& stats = scene.renderer.frame_stats();
    for (int frame = 0; frame < 4; ++frame) {
        (void)scene.frame(12.0);
    }
    CHECK(stats.fog_history_used);
    // The frame of the jump writes the new sky view, and the next one is lit by it.
    (void)scene.frame(0.0);
    CHECK_FALSE(stats.sky_environment_rebuilt);
    CHECK(scene.frame(0.0, "Sky specular") == 6);
    CHECK(stats.sky_environment_rebuilt);
    CHECK_FALSE(stats.fog_history_used);
    CHECK(scene.frame(0.0) == 0);
    CHECK(stats.fog_history_used);

    // A small step back after Stop is no jump of the hour, but the scene starts anew.
    (void)scene.frame(0.0);
    scene.input.reset_fog_history = true;
    (void)scene.frame(0.05);
    scene.input.reset_fog_history = false;
    CHECK(scene.frame(0.05, "Sky specular") == 6);
    CHECK_FALSE(stats.fog_history_used);
}

TEST_CASE("the fog starts anew when the light of the sky appears",
          "[scene_renderer][sky_environment][fog]") {
    ClockScene scene;
    const FrameStats& stats = scene.renderer.frame_stats();
    SECTION("with a clock") {}
    SECTION("without a clock") {
        scene.input.night = nullptr;
    }
    // Nothing of the sky lights the first frame, not even the constant ambient term.
    (void)scene.frame(12.0);
    CHECK_FALSE(stats.sky_environment_active);
    CHECK((test::FrameBlock(scene.device, scene.renderer).environment().flags &
           lighting::kEnvironmentFlagHasEnvironment) != 0);
    CHECK_FALSE(test::FrameBlock(scene.device, scene.renderer).sky_diffuse().valid());
    (void)scene.frame(12.0);
    CHECK(stats.sky_environment_active);
    CHECK_FALSE(stats.fog_history_used);
    (void)scene.frame(12.0);
    CHECK(stats.fog_history_used);
}
