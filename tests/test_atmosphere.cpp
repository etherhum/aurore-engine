// 0035:T001a, T002 and T002a (ADR-0033 sections 1 and 3): the atmosphere model's CPU reference
// integrator against analytic limits and the Earth defaults, the sky-view mapping and the
// aerial-perspective volume. It is the oracle of the GPU lookups (the GPU comparison runs on real
// hardware through samples/atmosphere_check, KI-0001).
#include <aurore/lighting/atmosphere.hpp>
#include <aurore/rhi/descriptor.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include <glm/geometric.hpp>
#include <limits>
#include <numbers>
#include <vector>

using namespace aurore::lighting;
using Catch::Approx;

namespace {

void set3(float (&out)[3], float x, float y, float z) {
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

// Earth radii with no medium at all.
AtmosphereParams vacuum() {
    AtmosphereParams params = make_atmosphere_params({});
    set3(params.rayleigh_scattering, 0.0F, 0.0F, 0.0F);
    set3(params.mie_scattering, 0.0F, 0.0F, 0.0F);
    set3(params.mie_extinction, 0.0F, 0.0F, 0.0F);
    set3(params.ozone_absorption, 0.0F, 0.0F, 0.0F);
    return params;
}

// A Rayleigh-only atmosphere of constant density (scale height infinite).
AtmosphereParams homogeneous(float r, float g, float b) {
    AtmosphereParams params = vacuum();
    params.rayleigh_exp_scale = 0.0F;
    params.mie_exp_scale = 0.0F;
    set3(params.rayleigh_scattering, r, g, b);
    return params;
}

double optical_depth(float transmittance) {
    return -std::log(static_cast<double>(transmittance));
}

} // namespace

TEST_CASE("make_atmosphere_params holds the Earth defaults of ADR-0033", "[atmosphere]") {
    const AtmosphereParams params = make_atmosphere_params({});
    CHECK(params.bottom_radius == 6360.0F);
    CHECK(params.top_radius == 6460.0F);
    CHECK(params.rayleigh_exp_scale == Approx(-1.0 / 8.0));
    CHECK(params.mie_exp_scale == Approx(-1.0 / 1.2));
    CHECK(params.rayleigh_scattering[0] == Approx(5.802e-3));
    CHECK(params.rayleigh_scattering[1] == Approx(13.558e-3));
    CHECK(params.rayleigh_scattering[2] == Approx(33.1e-3));
    for (int c = 0; c < 3; ++c) {
        CHECK(params.mie_scattering[c] == Approx(3.996e-3));
        CHECK(params.mie_extinction[c] == Approx(4.440e-3));
        CHECK(params.ground_albedo[c] == 0.0F);
    }
    CHECK(params.mie_phase_g == Approx(0.8));
    CHECK(params.ozone_absorption[0] == Approx(0.650e-3));
    CHECK(params.ozone_absorption[1] == Approx(1.881e-3));
    CHECK(params.ozone_absorption[2] == Approx(0.085e-3));
    CHECK(params.ozone_center == 25.0F);
    CHECK(params.ozone_half_width == 15.0F);
    CHECK(params.sun_angular_radius == Approx(0.004675));
    CHECK(params.flags == kAtmosphereFlagHasAtmosphere);
    CHECK(params.sun_direction[1] == 0.0F);
    CHECK(sizeof(AtmosphereParams) == aurore::rhi::kAtmosphereParamsSize);

    const AtmosphereParams hazy =
        make_atmosphere_params({.aerosol_density = 2.5F, .ground_albedo = {0.1F, 0.2F, 0.3F}});
    CHECK(hazy.mie_scattering[0] == Approx(2.5 * 3.996e-3));
    CHECK(hazy.mie_extinction[2] == Approx(2.5 * 4.440e-3));
    CHECK(hazy.rayleigh_scattering[2] == params.rayleigh_scattering[2]);
    CHECK(hazy.ground_albedo[1] == 0.2F);
}

TEST_CASE("atmosphere settings are validated and the medium comparison ignores the sun",
          "[atmosphere]") {
    CHECK(atmosphere_settings_error({}) == nullptr);
    CHECK(atmosphere_settings_error(
              {.aerosol_density = 0.0F, .ground_albedo = {1.0F, 1.0F, 1.0F}}) == nullptr);
    CHECK(atmosphere_settings_error({.aerosol_density = -0.1F}) != nullptr);
    CHECK(atmosphere_settings_error({.aerosol_density = std::numeric_limits<float>::quiet_NaN()}) !=
          nullptr);
    CHECK(atmosphere_settings_error({.ground_albedo = {0.0F, 1.5F, 0.0F}}) != nullptr);
    CHECK(atmosphere_settings_error(
              {.ground_albedo = {std::numeric_limits<float>::infinity(), 0.0F, 0.0F}}) != nullptr);

    const AtmosphereParams base = make_atmosphere_params({});
    AtmosphereParams moved_sun = base;
    set3(moved_sun.sun_direction, 0.0F, 1.0F, 0.0F);
    set3(moved_sun.camera_position, 0.0F, 6361.0F, 0.0F);
    CHECK(same_atmosphere_medium(base, moved_sun));
    CHECK_FALSE(same_atmosphere_medium(
        base, make_atmosphere_params({.ground_albedo = {0.3F, 0.3F, 0.3F}})));
    CHECK_FALSE(same_atmosphere_medium(base, make_atmosphere_params({.aerosol_density = 2.0F})));
    AtmosphereParams none{};
    CHECK_FALSE(same_atmosphere_medium(base, none));
    // The per-frame aerial-perspective flag (0035:T002a) is not the medium; the has-atmosphere
    // flag is.
    AtmosphereParams applied = base;
    applied.flags |= kAtmosphereFlagAerialPerspective;
    CHECK(same_atmosphere_medium(base, applied));
    AtmosphereParams unflagged = base;
    unflagged.flags &= ~kAtmosphereFlagHasAtmosphere;
    CHECK_FALSE(same_atmosphere_medium(base, unflagged));
}

TEST_CASE("the medium follows the exponential layers and the ozone tent", "[atmosphere]") {
    const AtmosphereParams params = make_atmosphere_params({});
    const AtmosphereMedium ground = sample_atmosphere_medium(params, 0.0F);
    CHECK(ground.rayleigh_scattering.z == Approx(33.1e-3));
    CHECK(ground.mie_scattering.x == Approx(3.996e-3));
    CHECK(ground.extinction.x == Approx(5.802e-3 + 4.440e-3)); // no ozone at the ground
    const AtmosphereMedium eight = sample_atmosphere_medium(params, 8.0F);
    CHECK(eight.rayleigh_scattering.y == Approx(13.558e-3 * std::exp(-1.0)));
    // Ozone peaks at 25 km and vanishes at 10 and 40 km.
    const float rayleigh_25 = 5.802e-3F * std::exp(-25.0F / 8.0F);
    const float mie_25 = 4.440e-3F * std::exp(-25.0F / 1.2F);
    CHECK(sample_atmosphere_medium(params, 25.0F).extinction.x ==
          Approx(rayleigh_25 + mie_25 + 0.650e-3).epsilon(1e-5));
    const AtmosphereMedium ten = sample_atmosphere_medium(params, 10.0F);
    CHECK(ten.extinction.z ==
          Approx(ten.rayleigh_scattering.z + 4.440e-3 * std::exp(-10.0 / 1.2)).epsilon(1e-5));
    // Below the ground is clamped to the ground.
    CHECK(sample_atmosphere_medium(params, -3.0F).extinction.x == Approx(ground.extinction.x));
}

TEST_CASE("phase functions integrate to one over the sphere", "[atmosphere]") {
    constexpr int kSteps = 20000;
    double rayleigh = 0.0;
    double mie = 0.0;
    for (int i = 0; i < kSteps; ++i) {
        const double mu = -1.0 + (i + 0.5) * 2.0 / kSteps;
        const double weight = 2.0 * std::numbers::pi * (2.0 / kSteps);
        rayleigh += rayleigh_phase(static_cast<float>(mu)) * weight;
        mie += cornette_shanks_phase(0.8F, static_cast<float>(mu)) * weight;
    }
    CHECK(rayleigh == Approx(1.0).epsilon(1e-4));
    CHECK(mie == Approx(1.0).epsilon(1e-3));
    CHECK(cornette_shanks_phase(0.8F, 1.0F) > cornette_shanks_phase(0.8F, -1.0F) * 100.0F);
}

TEST_CASE("the lookup mappings round-trip", "[atmosphere]") {
    const AtmosphereParams params = make_atmosphere_params({});
    for (const std::uint32_t size : {32U, 64U, 256U}) {
        CHECK(lookup_unit_from_uv(lookup_uv_from_unit(0.0F, size), size) ==
              Approx(0.0).margin(1e-6));
        CHECK(lookup_uv_from_unit(0.0F, size) == Approx(0.5 / size));
        CHECK(lookup_uv_from_unit(1.0F, size) == Approx(1.0 - 0.5 / size));
    }
    // Texel corners: the ground looking up, the top looking at its horizon.
    const RadiusZenith zenith = transmittance_r_mu_from_unit(params, {0.0F, 0.0F});
    CHECK(zenith.r == Approx(6360.0));
    CHECK(zenith.mu == Approx(1.0));
    const RadiusZenith ground_horizon = transmittance_r_mu_from_unit(params, {1.0F, 0.0F});
    CHECK(ground_horizon.mu == Approx(0.0).margin(1e-4));
    const RadiusZenith top = transmittance_r_mu_from_unit(params, {0.5F, 1.0F});
    CHECK(top.r == Approx(6460.0));

    for (const float altitude : {0.5F, 3.0F, 20.0F, 60.0F, 99.0F}) {
        const float r = params.bottom_radius + altitude;
        const float horizon =
            -std::sqrt(1.0F - (params.bottom_radius / r) * (params.bottom_radius / r));
        for (const float t : {0.0F, 0.2F, 0.5F, 0.9F, 1.0F}) {
            const float mu = horizon + (1.0F - horizon) * t;
            CAPTURE(altitude, mu);
            const glm::vec2 unit = transmittance_unit_from_r_mu(params, r, mu);
            const RadiusZenith back = transmittance_r_mu_from_unit(params, unit);
            CHECK(back.r == Approx(r).epsilon(1e-5));
            CHECK(back.mu == Approx(mu).margin(2e-3));
        }
    }
}

TEST_CASE("a vacuum transmits everything and scatters nothing", "[atmosphere]") {
    const AtmosphereParams params = vacuum();
    const glm::vec3 t = reference_transmittance(params, 6361.0F, 0.3F, 100);
    CHECK(t.x == 1.0F);
    CHECK(t.z == 1.0F);
    const glm::vec3 origin{0.0F, 6361.0F, 0.0F};
    const ScatteringResult sky =
        integrate_reference_scattering(params, origin, glm::normalize(glm::vec3(0.3F, 1.0F, 0.0F)),
                                       {0.0F, 1.0F, 0.0F}, 64, 64, nullptr);
    CHECK(sky.luminance.x == 0.0F);
    CHECK(sky.luminance.z == 0.0F);
    CHECK(sky.transmittance.y == 1.0F);
    const glm::vec3 ms = reference_multi_scattering(params, 0.5F, 1.0F, 40);
    CHECK(ms.x == 0.0F);
    CHECK(ms.z == 0.0F);
}

TEST_CASE("a homogeneous slab attenuates as exp(-beta * length)", "[atmosphere]") {
    const AtmosphereParams params = homogeneous(0.01F, 0.02F, 0.03F);
    // Straight up from 10 km: 90 km of medium.
    const glm::vec3 up = reference_transmittance(params, 6370.0F, 1.0F, 40);
    CHECK(up.x == Approx(std::exp(-0.9)).epsilon(1e-5));
    CHECK(up.z == Approx(std::exp(-2.7)).epsilon(1e-5));
    // A slanted ray: the chord to the top sphere.
    const float r = 6365.0F;
    const float mu = 0.25F;
    const double length =
        -r * mu + std::sqrt(static_cast<double>(r) * r * (mu * mu - 1.0) + 6460.0 * 6460.0);
    CHECK(distance_to_top(params, r, mu) == Approx(length).epsilon(1e-6));
    CHECK(optical_depth(reference_transmittance(params, r, mu, 40).y) ==
          Approx(0.02 * length).epsilon(1e-4));
    // Single scattering in an optically thin slab with the sun overhead, looking up: about
    // beta * L * phase(1) * mean sun transmittance (exact by the analytic step).
    const AtmosphereParams thin = homogeneous(1e-5F, 1e-5F, 1e-5F);
    const ScatteringResult sky = integrate_reference_scattering(
        thin, {0.0F, 6360.5F, 0.0F}, {0.0F, 1.0F, 0.0F}, {0.0F, 1.0F, 0.0F}, 200, 200, nullptr);
    CHECK(sky.luminance.x == Approx(1e-5 * 99.5 * rayleigh_phase(1.0F)).epsilon(2e-3));
}

TEST_CASE("Earth optical depths match the analytic zenith depth and the Chapman horizon",
          "[atmosphere]") {
    const AtmosphereParams params = make_atmosphere_params({});
    // A vertical ray's altitude is its distance: the depth is a sum of closed forms (the ozone
    // tent's area is its half-width).
    const glm::vec3 zenith = reference_transmittance(params, params.bottom_radius, 1.0F, 4000);
    const double rayleigh = 8.0 * (1.0 - std::exp(-100.0 / 8.0));
    const double mie = 1.2 * (1.0 - std::exp(-100.0 / 1.2));
    const double expected[3] = {5.802e-3 * rayleigh + 4.440e-3 * mie + 0.650e-3 * 15.0,
                                13.558e-3 * rayleigh + 4.440e-3 * mie + 1.881e-3 * 15.0,
                                33.1e-3 * rayleigh + 4.440e-3 * mie + 0.085e-3 * 15.0};
    for (int c = 0; c < 3; ++c) {
        CAPTURE(c);
        CHECK(optical_depth(zenith[c]) == Approx(expected[c]).epsilon(1e-3));
    }
    // Blue is attenuated most overhead.
    CHECK(zenith.z < zenith.y);
    CHECK(zenith.y < zenith.x);

    // Rayleigh only: the horizon/zenith depth ratio from the ground is the Chapman function at 90
    // degrees, sqrt(pi x / 2) (1 + 1 / (8x)) with x = R / H.
    AtmosphereParams rayleigh_only = vacuum();
    rayleigh_only.rayleigh_exp_scale = -1.0F / 8.0F;
    set3(rayleigh_only.rayleigh_scattering, 0.01F, 0.01F, 0.01F);
    const double x = 6360.0 / 8.0;
    const double chapman = std::sqrt(std::numbers::pi * x / 2.0) * (1.0 + 1.0 / (8.0 * x));
    const double horizon_depth =
        optical_depth(reference_transmittance(rayleigh_only, 6360.0F, 0.0F, 40000).x);
    const double zenith_depth =
        optical_depth(reference_transmittance(rayleigh_only, 6360.0F, 1.0F, 4000).x);
    CHECK(horizon_depth / zenith_depth == Approx(chapman).epsilon(5e-3));

    // The GPU pass's 40 steps stay within 2% of a converged march over the lookup (the largest
    // error, about 0.6%, is on near-horizon rays at the ground).
    for (const std::uint32_t y : {0U, 7U, 31U, 63U}) {
        for (const std::uint32_t x_texel : {0U, 64U, 200U, 255U}) {
            CAPTURE(x_texel, y);
            const glm::vec3 coarse = reference_transmittance_texel(params, x_texel, y);
            const glm::vec3 fine = reference_transmittance_texel(params, x_texel, y, 4000);
            for (int c = 0; c < 3; ++c) {
                CHECK(coarse[c] == Approx(fine[c]).epsilon(2e-2).margin(1e-4));
            }
        }
    }
}

TEST_CASE("the sun is hidden below the geometric horizon and reddens at sunset", "[atmosphere]") {
    const AtmosphereParams params = make_atmosphere_params({});
    CHECK(reference_sun_transmittance(params, params.bottom_radius, -0.01F, 100).x == 0.0F);
    CHECK(reference_sun_transmittance(params, params.bottom_radius + 10.0F, -0.01F, 100).x > 0.0F);
    CHECK(reference_sun_transmittance(params, params.bottom_radius + 10.0F, -0.2F, 100).x == 0.0F);
    const glm::vec3 noon = reference_sun_transmittance(params, params.bottom_radius, 1.0F, 200);
    const glm::vec3 sunset = reference_sun_transmittance(params, params.bottom_radius, 0.02F, 2000);
    CHECK(sunset.x > sunset.y);
    CHECK(sunset.y > sunset.z);
    CHECK(sunset.z < noon.z * 0.05F);
    CHECK(noon.x > 0.85F);
}

TEST_CASE("the reference sky is blue overhead at noon and brighter toward the horizon",
          "[atmosphere]") {
    const AtmosphereParams params = make_atmosphere_params({});
    const glm::vec3 eye{0.0F, params.bottom_radius + 0.2F, 0.0F};
    const glm::vec3 sun = glm::normalize(glm::vec3(0.3F, 1.0F, 0.0F));
    const ScatteringResult zenith =
        integrate_reference_scattering(params, eye, {0.0F, 1.0F, 0.0F}, sun, 64, 100, nullptr);
    CHECK(zenith.luminance.z > zenith.luminance.y);
    CHECK(zenith.luminance.y > zenith.luminance.x);
    CHECK(zenith.luminance.z > 0.0F);
    const ScatteringResult horizon = integrate_reference_scattering(
        params, eye, glm::normalize(glm::vec3(0.0F, 0.02F, -1.0F)), sun, 64, 100, nullptr);
    CHECK(horizon.luminance.y > zenith.luminance.y);
    CHECK(horizon.transmittance.z < zenith.transmittance.z);
}

TEST_CASE("multiple scattering is positive, bounded and grows with the ground albedo",
          "[atmosphere]") {
    const AtmosphereParams dark = make_atmosphere_params({});
    const AtmosphereParams bright = make_atmosphere_params({.ground_albedo = {0.8F, 0.8F, 0.8F}});
    const glm::vec3 noon = reference_multi_scattering(dark, 1.0F, 0.0F, 40);
    const glm::vec3 bright_noon = reference_multi_scattering(bright, 1.0F, 0.0F, 40);
    for (int c = 0; c < 3; ++c) {
        CAPTURE(c);
        CHECK(std::isfinite(noon[c]));
        CHECK(noon[c] > 0.0F);
        // Psi per unit illuminance stays well below the isotropic bound 1 / (4 pi).
        CHECK(noon[c] < 1.0F / (4.0F * std::numbers::pi_v<float>));
        CHECK(bright_noon[c] > noon[c]);
    }
    CHECK(noon.z > noon.x); // Rayleigh dominates: blue
    // The top row (altitude = the atmosphere's height) is continuous with the row just below it:
    // its rays start strictly inside the atmosphere, so grazing exits are not dropped.
    for (const float mu_s : {-0.2F, 0.1F, 0.7F}) {
        CAPTURE(mu_s);
        const glm::vec3 top = reference_multi_scattering(dark, mu_s, 100.0F, 40);
        const glm::vec3 below = reference_multi_scattering(dark, mu_s, 99.9F, 40);
        for (int c = 0; c < 3; ++c) {
            CHECK(top[c] == Approx(below[c]).epsilon(5e-2).margin(1e-7));
        }
    }
    // Night at the ground: no direct sun anywhere the rays reach low, far less than noon.
    const glm::vec3 night = reference_multi_scattering(dark, -1.0F, 0.0F, 40);
    CHECK(night.z < noon.z * 0.05F);
}

TEST_CASE("a multiple-scattering table samples its texels bilinearly", "[atmosphere]") {
    const AtmosphereParams params = make_atmosphere_params({});
    MultiScatteringTable table;
    table.size = 2;
    table.texels = {{0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {0.0F, 2.0F, 0.0F}, {1.0F, 2.0F, 4.0F}};
    CHECK(table.sample(params, -1.0F, 0.0F).x == 0.0F);
    CHECK(table.sample(params, 1.0F, 0.0F).x == 1.0F);
    CHECK(table.sample(params, 1.0F, 100.0F).z == 4.0F);
    const glm::vec3 centre = table.sample(params, 0.0F, 50.0F);
    CHECK(centre.x == Approx(0.5));
    CHECK(centre.y == Approx(1.0));
    CHECK(centre.z == Approx(1.0));
    CHECK(MultiScatteringTable{}.sample(params, 0.0F, 0.0F).x == 0.0F);

    const glm::vec2 corner = multi_scattering_mu_s_altitude(params, 31, 31);
    CHECK(corner.x == Approx(1.0));
    CHECK(corner.y == Approx(100.0));
    CHECK(glm::length(multi_scattering_direction(7, 64)) == Approx(1.0));
}

// 0035:T002 (ADR-0033 sections 1 and 5): the sky-view mapping, the camera in the planet frame, the
// sun's transmittance from the camera and the reference sky-view texels.

TEST_CASE("the sky-view mapping round-trips and puts the horizon on the middle row",
          "[atmosphere][sky_view]") {
    const AtmosphereParams params = make_atmosphere_params({});
    for (const float altitude : {0.01F, 2.0F, 40.0F}) {
        CAPTURE(altitude);
        const float r = params.bottom_radius + altitude;
        const float horizon_mu =
            -std::sqrt(1.0F - (params.bottom_radius / r) * (params.bottom_radius / r));
        CHECK(sky_view_unit_from_view(params, r, {.mu = 1.0F, .cos_azimuth = 1.0F}).y ==
              Approx(0.0F).margin(1e-6));
        CHECK(sky_view_unit_from_view(params, r, {.mu = -1.0F, .cos_azimuth = 1.0F}).y ==
              Approx(1.0F).margin(1e-6));
        CHECK(sky_view_unit_from_view(params, r, {.mu = horizon_mu, .cos_azimuth = 1.0F}).y ==
              Approx(0.5F).margin(1e-3));
        // Toward the sun is x 0, away from it x 1.
        CHECK(sky_view_unit_from_view(params, r, {.mu = 0.5F, .cos_azimuth = 1.0F}).x ==
              Approx(0.0F).margin(1e-6));
        CHECK(sky_view_unit_from_view(params, r, {.mu = 0.5F, .cos_azimuth = -1.0F}).x ==
              Approx(1.0F).margin(1e-6));
        // Above the horizon is the upper half, below it the lower half.
        CHECK(sky_view_unit_from_view(params, r, {.mu = 0.1F, .cos_azimuth = 0.0F}).y < 0.5F);
        CHECK(sky_view_unit_from_view(params, r, {.mu = -0.5F, .cos_azimuth = 0.0F}).y > 0.5F);
        for (int i = 0; i <= 10; ++i) {
            for (int j = 0; j <= 10; ++j) {
                const glm::vec2 unit{static_cast<float>(i) / 10.0F, static_cast<float>(j) / 10.0F};
                CAPTURE(unit.x, unit.y);
                const SkyViewDirection view = sky_view_view_from_unit(params, r, unit);
                const glm::vec2 back = sky_view_unit_from_view(params, r, view);
                CHECK(back.x == Approx(unit.x).margin(2e-3));
                CHECK(back.y == Approx(unit.y).margin(2e-3));
            }
        }
    }
}

TEST_CASE("the camera sits above the pole at its clamped altitude", "[atmosphere][sky_view]") {
    const AtmosphereParams params = make_atmosphere_params({});
    const float height = params.top_radius - params.bottom_radius;
    // Altitudes are read back from a radius of about 6360 km, whose float spacing is about 0.5 m.
    const auto altitude_of = [&](float y) {
        const glm::vec3 camera = atmosphere_camera_position(params, {123.0F, y, -45.0F});
        CHECK(camera.x == 0.0F);
        CHECK(camera.z == 0.0F);
        return camera.y - params.bottom_radius;
    };
    CHECK(altitude_of(1500.0F) == Approx(1.5F).margin(1e-3));
    // Scene metres near the ground start the rays just above it, never below.
    CHECK(altitude_of(2.0F) == Approx(kAtmosphereGroundOffset).margin(1e-3));
    CHECK(altitude_of(-50.0F) == Approx(kAtmosphereGroundOffset).margin(1e-3));
    CHECK(altitude_of(1.0e9F) == Approx(height - kAtmosphereGroundOffset).margin(1e-3));
    CHECK(altitude_of(std::numeric_limits<float>::quiet_NaN()) ==
          Approx(kAtmosphereGroundOffset).margin(1e-3));
}

TEST_CASE("the sun's transmittance from the camera is the lookup's and vanishes below the horizon",
          "[atmosphere][sky_view]") {
    const AtmosphereParams params = make_atmosphere_params({});
    const glm::vec3 camera = atmosphere_camera_position(params, {0.0F, 2.0F, 0.0F});
    const float r = glm::length(camera);
    const glm::vec3 noon = sun_transmittance_at(params, camera, {0.0F, 1.0F, 0.0F});
    const glm::vec3 expected =
        reference_transmittance(params, r, 1.0F, kAtmosphereTransmittanceSteps);
    CHECK(noon.x == expected.x);
    CHECK(noon.y == expected.y);
    CHECK(noon.z == expected.z);
    CHECK(noon.x > noon.z); // Rayleigh scatters blue most
    CHECK(noon.z > 0.6F);
    const glm::vec3 low =
        sun_transmittance_at(params, camera, glm::normalize(glm::vec3(1.0F, 0.05F, 0.0F)));
    CHECK(low.x / low.z > noon.x / noon.z); // a low sun reddens
    const glm::vec3 below =
        sun_transmittance_at(params, camera, glm::normalize(glm::vec3(1.0F, -0.2F, 0.0F)));
    CHECK(below == glm::vec3(0.0F));
    CHECK(sun_transmittance_at(params, glm::vec3(0.0F), {0.0F, 1.0F, 0.0F}) == glm::vec3(0.0F));
}

TEST_CASE(
    "the reference sky view is blue overhead, bright at the horizon and warm toward a low sun",
    "[atmosphere][sky_view]") {
    AtmosphereParams params = make_atmosphere_params({});
    const glm::vec3 camera = atmosphere_camera_position(params, {0.0F, 2.0F, 0.0F});
    set3(params.camera_position, camera.x, camera.y, camera.z);
    const auto texel = [&](float sun_mu, std::uint32_t x, std::uint32_t y) {
        const glm::vec3 sun =
            glm::normalize(glm::vec3(std::sqrt(1.0F - sun_mu * sun_mu), sun_mu, 0.0F));
        set3(params.sun_direction, sun.x, sun.y, sun.z);
        return reference_sky_view_texel(params, x, y, kAtmosphereSkyViewSteps, 40, nullptr);
    };
    // The row just above the horizon (the horizon is unit 0.5 of 107 rows).
    constexpr std::uint32_t kAboveHorizon = (kAtmosphereSkyViewHeight - 1) / 2 - 1;
    const glm::vec3 zenith = texel(0.9F, 0, 0);
    CHECK(zenith.z > zenith.y);
    CHECK(zenith.y > zenith.x);
    const glm::vec3 horizon = texel(0.9F, kAtmosphereSkyViewWidth / 2, kAboveHorizon);
    CHECK(horizon.x + horizon.y + horizon.z > zenith.x + zenith.y + zenith.z);

    const glm::vec3 noon_toward_sun = texel(0.9F, 0, kAboveHorizon);
    const glm::vec3 sunset_toward_sun = texel(0.03F, 0, kAboveHorizon);
    CHECK(sunset_toward_sun.x / sunset_toward_sun.z > noon_toward_sun.x / noon_toward_sun.z);
    // The sky dims as the sun sets.
    const glm::vec3 sunset_zenith = texel(0.03F, 0, 0);
    CHECK(sunset_zenith.z < zenith.z);
}

TEST_CASE("the aerial-perspective slices are quadratic in distance and the mapping round-trips",
          "[atmosphere][aerial_perspective]") {
    CHECK(aerial_perspective_slice_distance(0.0F) == 0.0F);
    CHECK(aerial_perspective_slice_distance(1.0F) == Approx(kAtmosphereAerialPerspectiveRange));
    CHECK(aerial_perspective_slice_distance(0.5F) ==
          Approx(kAtmosphereAerialPerspectiveRange * 0.25F));
    float previous = -1.0F;
    for (std::uint32_t z = 0; z < kAtmosphereAerialPerspectiveSize; ++z) {
        CAPTURE(z);
        const float w =
            (static_cast<float>(z) + 0.5F) / static_cast<float>(kAtmosphereAerialPerspectiveSize);
        const float distance = aerial_perspective_slice_distance(w);
        CHECK(distance > previous);
        previous = distance;
        CHECK(aerial_perspective_slice_coordinate(distance) == Approx(w).margin(1e-6));
    }
    // The first slice is a few metres deep, the last ends near the range.
    CHECK(aerial_perspective_slice_distance(0.5F / kAtmosphereAerialPerspectiveSize) < 0.01F);
    // Out of range: clamped to the volume.
    CHECK(aerial_perspective_slice_coordinate(1000.0F) == 1.0F);
    CHECK(aerial_perspective_slice_coordinate(-1.0F) == 0.0F);
    CHECK(aerial_perspective_slice_coordinate(std::numeric_limits<float>::quiet_NaN()) == 0.0F);
}

TEST_CASE("the aerial-perspective columns follow the camera ray basis",
          "[atmosphere][aerial_perspective]") {
    const glm::vec3 forward{0.0F, 0.0F, -1.0F};
    const glm::vec3 right{0.8F, 0.0F, 0.0F}; // tan(fov / 2) * aspect
    const glm::vec3 up{0.0F, 0.6F, 0.0F};
    constexpr std::uint32_t kLast = kAtmosphereAerialPerspectiveSize - 1;
    // Texel (0, 0) is the top-left of the screen (NDC y is down).
    const glm::vec3 top_left = aerial_perspective_ray(forward, right, up, 0, 0);
    CHECK(glm::length(top_left) == Approx(1.0F));
    CHECK(top_left.x < 0.0F);
    CHECK(top_left.y > 0.0F);
    const glm::vec3 bottom_right = aerial_perspective_ray(forward, right, up, kLast, kLast);
    CHECK(bottom_right.x == Approx(-top_left.x));
    CHECK(bottom_right.y == Approx(-top_left.y));
    // The texel centres stop half a texel inside the screen's edges.
    const float edge = 1.0F - 1.0F / kAtmosphereAerialPerspectiveSize;
    CHECK(top_left.x / -top_left.z == Approx(-edge * right.x));
    CHECK(top_left.y / -top_left.z == Approx(edge * up.y));
}

namespace {

AtmosphereParams aerial_params(float aerosol_density, float sun_mu) {
    AtmosphereParams params = make_atmosphere_params({.aerosol_density = aerosol_density});
    const glm::vec3 camera = atmosphere_camera_position(params, {0.0F, 2.0F, 0.0F});
    set3(params.camera_position, camera.x, camera.y, camera.z);
    const glm::vec3 sun =
        glm::normalize(glm::vec3(std::sqrt(1.0F - sun_mu * sun_mu), sun_mu, 0.0F));
    set3(params.sun_direction, sun.x, sun.y, sun.z);
    return params;
}

} // namespace

TEST_CASE("the reference aerial perspective hazes the distance and more with more aerosol",
          "[atmosphere][aerial_perspective]") {
    constexpr std::uint32_t kLast = kAtmosphereAerialPerspectiveSize - 1;
    constexpr std::uint32_t kMiddle = kAtmosphereAerialPerspectiveSize / 2;
    // A horizontal ray at right angles to a high sun.
    const glm::vec3 across{0.0F, 0.0F, -1.0F};
    const AtmosphereParams earth = aerial_params(1.0F, 0.8F);
    const std::vector<glm::vec4> column =
        reference_aerial_perspective_column(earth, across, kAtmosphereTransmittanceSteps, nullptr);
    REQUIRE(column.size() == kAtmosphereAerialPerspectiveSize);

    // The first slice, a few metres away, is clear; the transmittance falls and the in-scattered
    // light grows slice after slice.
    CHECK(column[0].w > 0.999F);
    CHECK(column[0].x < 1e-5F);
    for (std::uint32_t z = 1; z < kAtmosphereAerialPerspectiveSize; ++z) {
        CAPTURE(z);
        CHECK(column[z].w < column[z - 1].w);
        CHECK(column[z].w > 0.0F);
        for (int c = 0; c < 3; ++c) {
            CHECK(column[z][c] > column[z - 1][c]);
        }
    }
    // About 31 km of air near the ground: a strong haze, bluish away from the sun.
    CHECK(column[kLast].w < 0.6F);
    CHECK(column[kLast].z > column[kLast].x);

    // More aerosol: less transmittance and more in-scattered light at the same distance.
    const std::vector<glm::vec4> hazy = reference_aerial_perspective_column(
        aerial_params(3.0F, 0.8F), across, kAtmosphereTransmittanceSteps, nullptr);
    CHECK(hazy[kMiddle].w < column[kMiddle].w);
    CHECK(hazy[kMiddle].x > column[kMiddle].x);

    // No medium: no haze.
    AtmosphereParams empty = vacuum();
    std::memcpy(empty.camera_position, earth.camera_position, sizeof(empty.camera_position));
    std::memcpy(empty.sun_direction, earth.sun_direction, sizeof(empty.sun_direction));
    const std::vector<glm::vec4> clear =
        reference_aerial_perspective_column(empty, across, kAtmosphereTransmittanceSteps, nullptr);
    CHECK(clear[kLast].w == Approx(1.0F));
    CHECK(clear[kLast].x == 0.0F);
}

TEST_CASE("the reference aerial perspective is warmer toward a low sun and ignores the ground",
          "[atmosphere][aerial_perspective]") {
    constexpr std::uint32_t kLast = kAtmosphereAerialPerspectiveSize - 1;
    const glm::vec3 toward_sun_low = glm::normalize(glm::vec3(1.0F, 0.0F, 0.0F));
    const std::vector<glm::vec4> low = reference_aerial_perspective_column(
        aerial_params(1.0F, 0.05F), toward_sun_low, kAtmosphereTransmittanceSteps, nullptr);
    const std::vector<glm::vec4> high = reference_aerial_perspective_column(
        aerial_params(1.0F, 0.9F), toward_sun_low, kAtmosphereTransmittanceSteps, nullptr);
    CHECK(low[kLast].x / low[kLast].z > high[kLast].x / high[kLast].z);

    // A ray down into the planet keeps marching through the medium at ground level (the scene's
    // geometry ends it, not the planet): it still hazes, like a horizontal ray.
    const glm::vec3 down = glm::normalize(glm::vec3(0.0F, -0.2F, -1.0F));
    const std::vector<glm::vec4> below = reference_aerial_perspective_column(
        aerial_params(1.0F, 0.8F), down, kAtmosphereTransmittanceSteps, nullptr);
    CHECK(below[kLast].w < 0.6F);
    CHECK(below[kLast].x > 0.0F);
    // A ray straight up thins out quickly: less haze than along the ground.
    const std::vector<glm::vec4> up =
        reference_aerial_perspective_column(aerial_params(1.0F, 0.8F), glm::vec3(0.0F, 1.0F, 0.0F),
                                            kAtmosphereTransmittanceSteps, nullptr);
    CHECK(up[kLast].w > below[kLast].w);
}
