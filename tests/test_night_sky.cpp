// 0055:T002 (ADR-0059 Decisions 3 and 4): the moon's strength, the sun and the moon in one light
// slot, the steps of the light from evening to morning and the renderer's passes for two sources.
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/lighting/night_sky.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/world/time_of_day.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <optional>
#include <span>

#include "frame_block.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

constexpr float kSunLux = 100000.0F;
const core::Vec3 kCamera{0.0F, 2.0F, 0.0F};

core::Vec3 vec(const float (&v)[3]) {
    return {v[0], v[1], v[2]};
}

lighting::LightData sun_at(const core::Vec3& to_sun) {
    lighting::LightData sun{};
    sun.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    for (int c = 0; c < 3; ++c) {
        sun.position_or_direction[c] = -to_sun[c];
        sun.color[c] = 1.0F;
    }
    sun.intensity = kSunLux;
    return sun;
}

// The record and the key light at `hour`.
struct Hour {
    lighting::AtmosphereParams air = lighting::make_atmosphere_params({});
    lighting::LightData key{};

    Hour(const world::TimeOfDay& time, double hour) {
        const lighting::LightData sun = sun_at(world::direction_to_sun(time, hour));
        LightSet lights = prepare_lights(std::span(&sun, 1));
        const lighting::NightSky night{.to_moon = world::direction_to_moon(time, hour),
                                       .stars = world::sun_rotation(time, hour)};
        (void)couple_sun_to_atmosphere(lights, air, kCamera, &night);
        key = lights.lights[0];
    }
    [[nodiscard]] bool moon_is_key() const {
        return (air.flags & lighting::kAtmosphereFlagMoonIsKey) != 0;
    }
    // The green of the key light (lux).
    [[nodiscard]] float direct() const {
        return key.color[1] * key.intensity;
    }
    // The green luminance of the sky along `ray`, with the accuracy of the renderer's.
    [[nodiscard]] float sky(const core::Vec3& ray) const {
        static const lighting::MultiScatteringTable kMultiple =
            lighting::build_reference_multi_scattering(lighting::make_atmosphere_params({}), 40);
        const auto of = [&](const float (&toward)[3], const float (&illuminance)[3]) {
            return lighting::integrate_reference_scattering(air, vec(air.camera_position), ray,
                                                            vec(toward), 32, 40, &kMultiple)
                       .luminance.y *
                   illuminance[1];
        };
        return of(air.sun_direction, air.sun_illuminance) +
               of(air.other_direction, air.other_illuminance);
    }
};

} // namespace

TEST_CASE("the moon is as bright as its phase makes it", "[lighting][night]") {
    const core::Vec3 to_sun{1.0F, 0.0F, 0.0F};
    const auto at = [&](float phase) { // the angle that it lacks to stand opposite
        const float angle = glm::radians(180.0F - phase);
        return lighting::moon_illuminance(to_sun, {std::cos(angle), std::sin(angle), 0.0F});
    };
    CHECK(at(0.0F) == Approx(lighting::kFullMoonIlluminance));
    // Half of its disc lit, it gives about a twelfth of the light.
    CHECK(at(90.0F) / at(0.0F) == Approx(0.091F).margin(0.01F));
    CHECK(at(180.0F) == 0.0F);
    for (int degree = 1; degree <= 180; ++degree) {
        const auto phase = static_cast<float>(degree);
        CAPTURE(phase);
        CHECK(at(phase) <= at(phase - 1.0F));
    }
}

TEST_CASE("the moon takes the light slot of a sun that is down", "[scene_renderer][night]") {
    const world::TimeOfDay time{}; // a full moon
    const Hour noon(time, 12.0);
    CHECK_FALSE(noon.moon_is_key());
    CHECK(noon.air.key_strength == 1.0F);
    CHECK(vec(noon.air.sun_illuminance) == core::Vec3(kSunLux));
    CHECK(glm::length(vec(noon.air.other_direction) - world::direction_to_moon(time, 12.0)) <
          1.0e-5F);

    const Hour midnight(time, 0.0);
    CHECK(midnight.moon_is_key());
    CHECK(midnight.air.key_strength == 1.0F);
    const core::Vec3 to_moon = world::direction_to_moon(time, 0.0);
    CHECK(glm::length(vec(midnight.key.position_or_direction) + to_moon) < 1.0e-5F);
    CHECK(glm::length(vec(midnight.air.sun_direction) - to_moon) < 1.0e-5F);
    CHECK(glm::length(vec(midnight.air.other_direction) - world::direction_to_sun(time, 0.0)) <
          1.0e-5F);
    CHECK(midnight.air.sun_illuminance[0] == Approx(kSunLux * lighting::kFullMoonIlluminance));
    CHECK(midnight.direct() > 0.1F);
    CHECK(midnight.direct() < 0.25F);

    // A new moon gives nothing, and one that is down neither.
    CHECK(Hour(world::TimeOfDay{.moon_phase = 0.0F}, 0.0).direct() == 0.0F);
    CHECK(Hour(world::TimeOfDay{.moon_phase = 0.25F}, 2.0).direct() == 0.0F);
}

TEST_CASE("a sky without a clock keeps the sun as it is", "[scene_renderer][night]") {
    const lighting::LightData sun = sun_at(glm::normalize(core::Vec3{0.9F, 0.01F, 0.2F}));
    LightSet lights = prepare_lights(std::span(&sun, 1));
    lighting::AtmosphereParams air = lighting::make_atmosphere_params({});
    const core::Vec3 transmittance = couple_sun_to_atmosphere(lights, air, kCamera);
    CHECK((air.flags & lighting::kAtmosphereFlagNight) == 0);
    CHECK(air.sun_lookup_scale == 1.0F);
    CHECK(air.key_strength == 1.0F);
    CHECK(vec(air.haze_illuminance) == vec(air.sun_illuminance));
    CHECK(transmittance ==
          lighting::sun_transmittance_at(air, vec(air.camera_position), vec(air.sun_direction)));
}

TEST_CASE("from evening to morning no minute changes the light by a visible step",
          "[scene_renderer][night]") {
    // The sky itself loses up to 0.40 stops in a minute of dusk, with the sun 9 degrees down. Below
    // the least level there is no light that an exposure shows.
    constexpr float kMostStops = 0.45F;
    constexpr float kLeast = 1.0e-3F;
    for (const float phase : {0.5F, 0.3F, 0.7F}) {
        const world::TimeOfDay time{.moon_phase = phase};
        std::optional<Hour> last;
        float last_ground = 0.0F;
        float last_sky = 0.0F;
        int handovers = 0;
        for (int minute = 17 * 60; minute <= 31 * 60; ++minute) {
            CAPTURE(phase, minute);
            const Hour now(time, std::fmod(minute / 60.0, 24.0));
            const float zenith = now.sky({0.0F, 1.0F, 0.0F});
            const float sky = 0.5F * (now.sky(glm::normalize(core::Vec3{1.0F, 0.2F, 0.3F})) +
                                      now.sky(glm::normalize(core::Vec3{-1.0F, 0.2F, 0.3F})));
            // What a surface that faces the light half has from it and from the sky.
            const float ground = (0.5F * now.direct()) + (3.14F * 0.5F * (zenith + sky)) + kLeast;
            if (last) {
                CHECK(std::abs(std::log2(ground / last_ground)) < kMostStops);
                CHECK(std::abs(std::log2((sky + kLeast) / (last_sky + kLeast))) < kMostStops);
                if (now.moon_is_key() != last->moon_is_key()) {
                    ++handovers;
                    CHECK(now.direct() + last->direct() < 0.01F * ground);
                }
            }
            last = now;
            last_ground = ground;
            last_sky = sky;
        }
        CHECK(handovers == 2);
    }
}

TEST_CASE("the sky view holds the light of a dusk in the range of a half float",
          "[scene_renderer][night]") {
    for (const double hour : {18.0, 18.5, 18.75, 19.0, 19.25, 19.5}) {
        CAPTURE(hour);
        const Hour dusk(world::TimeOfDay{}, hour);
        const std::uint32_t sun = dusk.moon_is_key() ? 1 : 0;
        float brightest = 0.0F;
        for (const std::uint32_t y : {20U, 45U, 52U}) {
            const core::Vec3 texel =
                lighting::reference_sky_view_texel(dusk.air, 0, y, 16, 12, nullptr, sun);
            brightest = std::max({brightest, texel.x, texel.y, texel.z});
        }
        CHECK(brightest > 2.0e-3F);
        CHECK(brightest < 1.0F);
    }
}

TEST_CASE("the light of a deep dusk falls evenly between the steps of its lookup",
          "[lighting][night]") {
    const lighting::AtmosphereParams day = lighting::make_atmosphere_params({});
    lighting::AtmosphereParams night = day;
    night.flags |= lighting::kAtmosphereFlagNight;
    const lighting::MultiScatteringTable table =
        lighting::build_reference_multi_scattering(day, 40);
    for (const float altitude : {1.0F, 20.0F}) {
        for (int step = 0; step < 14; ++step) {
            const float elevation = -10.0F + (0.9F * static_cast<float>(step));
            CAPTURE(altitude, elevation);
            const float mu = std::sin(glm::radians(elevation));
            const float truth = lighting::reference_multi_scattering(day, mu, altitude, 40).y;
            CHECK(lighting::reference_multi_scattering(night, mu, altitude, 40).y == truth);
            // A linear mix is up to 4.5 times too bright.
            CHECK(table.sample(night, mu, altitude).y == Approx(truth).epsilon(0.25));
        }
        // By day it is the linear mix of a sky without a clock.
        const float by_day = table.sample(day, 0.5F, altitude).y;
        CHECK(table.sample(night, 0.5F, altitude).y == Approx(by_day).epsilon(1.0e-5));
    }
}

TEST_CASE("the haze adds up the light of sun and moon", "[scene_renderer][night]") {
    const Hour dusk(world::TimeOfDay{}, 18.6);
    const core::Vec3 ray = glm::normalize(core::Vec3{-0.8F, 0.1F, 0.4F});
    lighting::AtmosphereParams key = dusk.air;
    key.flags &= ~lighting::kAtmosphereFlagNight;
    lighting::AtmosphereParams other = key;
    std::ranges::copy(dusk.air.other_direction, other.sun_direction);
    const auto both = lighting::reference_aerial_perspective_column(dusk.air, ray, 12, nullptr);
    const auto one = lighting::reference_aerial_perspective_column(key, ray, 12, nullptr);
    const auto two = lighting::reference_aerial_perspective_column(other, ray, 12, nullptr);
    for (const std::size_t slice : {5U, 20U, 31U}) {
        for (int c = 0; c < 3; ++c) {
            const float expected = (one[slice][c] * dusk.air.sun_illuminance[c]) +
                                   (two[slice][c] * dusk.air.other_illuminance[c]);
            CHECK(both[slice][c] * dusk.air.haze_illuminance[c] == Approx(expected).epsilon(0.001));
        }
        CHECK(both[slice].w == Approx(one[slice].w));
    }
}

TEST_CASE("a night renders the sky of both sources and lights the scene again when the moon moves",
          "[scene_renderer][night]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    desc.light_culling = false;
    desc.atmosphere = true;
    SceneRenderer renderer(device, desc);
    const world::TimeOfDay time{};
    const lighting::LightData sun = sun_at(world::direction_to_sun(time, 0.0));
    lighting::NightSky night{.to_moon = world::direction_to_moon(time, 0.0)};
    const lighting::AtmosphereSettings settings{};
    FrameInput input;
    input.render_width = 64;
    input.render_height = 64;
    input.lights = std::span(&sun, 1);
    input.atmosphere = &settings;
    input.night = &night;
    const auto draw = [&] {
        renderer.begin_frame(input);
        REQUIRE(device.render_frame([&](rhi::CommandList& cmd) {
            test::ViewGraph(device).record_prepasses(renderer, cmd);
        }));
    };
    draw();
    CHECK(renderer.frame_stats().moon_is_key);
    const auto* sky = device.sampled_image_desc(
        test::FrameBlock(device, renderer).values().sampled("atmosphere_sky_view"));
    REQUIRE(sky != nullptr);
    CHECK(sky->array_layers == 2);

    const lighting::AtmosphereParams record = test::FrameBlock(device, renderer).atmosphere();
    lighting::AtmosphereParams moved = record;
    CHECK(same_sky_lighting(record, moved));
    moved.other_direction[0] += 0.1F;
    CHECK_FALSE(same_sky_lighting(record, moved));
    moved = record;
    moved.flags &= ~lighting::kAtmosphereFlagNight;
    CHECK_FALSE(same_sky_lighting(record, moved));

    // Without its night the same sun is below the horizon and gives no light.
    input.night = nullptr;
    draw();
    CHECK_FALSE(renderer.frame_stats().moon_is_key);
    CHECK(renderer.frame_stats().sun_transmittance == core::Vec3(0.0F));
}
