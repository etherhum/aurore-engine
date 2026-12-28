// 0036:T001a (ADR-0034 sections 1, 3 and 7): the volumetric height fog's settings and record and
// its CPU reference - the density, the closed-form optical depth against a fine numerical
// integration and closed forms, the Henyey-Greenstein phase (normalisation, mean cosine, peak),
// the exponential slice mapping, Frostbite's segment integration against its closed forms and the
// analytic fog against the integrated segments.
#include <aurore/core/camera.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/world/fog_settings.hpp>
#include <aurore/world/wind_settings.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <glm/vector_relational.hpp>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

using aurore::lighting::FogIntegration;
using aurore::lighting::FogParams;
using aurore::lighting::FogSettings;
using aurore::lighting::FogSliceMedium;
using Catch::Approx;
namespace lighting = aurore::lighting;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

FogParams fog(float density, float base_height, float falloff) {
    FogSettings settings;
    settings.density = density;
    settings.base_height = base_height;
    settings.height_falloff = falloff;
    settings.albedo = {0.9F, 0.8F, 0.7F};
    return lighting::make_fog_params(settings);
}

// The optical depth by a midpoint march of `steps` steps, in double.
double marched_optical_depth(const FogParams& params, const glm::vec3& origin,
                             const glm::vec3& direction, float distance, int steps) {
    const double dt = static_cast<double>(distance) / steps;
    double sum = 0.0;
    for (int i = 0; i < steps; ++i) {
        const double t = (i + 0.5) * dt;
        const auto height = static_cast<float>(static_cast<double>(origin.y) +
                                               (static_cast<double>(direction.y) * t));
        sum += static_cast<double>(lighting::height_fog_extinction(params, height)) * dt;
    }
    return sum;
}

} // namespace

TEST_CASE("fog settings: defaults are valid, every out-of-range field is named, and the scene "
          "module repeats the same defaults and ranges",
          "[lighting][fog]") {
    const FogSettings defaults;
    CHECK(lighting::fog_settings_error(defaults) == nullptr);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const auto broken = [&](auto mutate) {
        FogSettings settings;
        mutate(settings);
        return lighting::fog_settings_error(settings);
    };
    CHECK(broken([](FogSettings& s) { s.density = -0.001F; }) != nullptr);
    CHECK(broken([&](FogSettings& s) { s.density = nan; }) != nullptr);
    CHECK(broken([&](FogSettings& s) { s.base_height = nan; }) != nullptr);
    CHECK(broken([](FogSettings& s) { s.height_falloff = -1.0F; }) != nullptr);
    CHECK(broken([](FogSettings& s) { s.albedo = {0.5F, 1.1F, 0.5F}; }) != nullptr);
    CHECK(broken([](FogSettings& s) { s.albedo = {0.5F, 0.5F, -0.1F}; }) != nullptr);
    CHECK(broken([](FogSettings& s) { s.anisotropy = 0.995F; }) != nullptr);
    CHECK(broken([](FogSettings& s) { s.anisotropy = -1.0F; }) != nullptr);
    CHECK(broken([](FogSettings& s) { s.noise_strength = 1.5F; }) != nullptr);
    CHECK(broken([](FogSettings& s) { s.noise_scale = 0.0F; }) != nullptr);
    CHECK(broken([&](FogSettings& s) { s.wind = {0.0F, nan, 0.0F}; }) != nullptr);
    CHECK(broken([](FogSettings& s) { s.volumetric_distance = 0.5F; }) != nullptr);
    CHECK(broken([](FogSettings& s) { s.volumetric_distance = 1000.5F; }) != nullptr);
    // The limits themselves are valid.
    CHECK(broken([](FogSettings& s) {
              s.anisotropy = -lighting::kFogMaxAnisotropy;
              s.volumetric_distance = lighting::kFogMinVolumetricDistance;
              s.density = 0.0F;
              s.height_falloff = 0.0F;
              s.noise_strength = 1.0F;
          }) == nullptr);
    CHECK(broken([](FogSettings& s) {
              s.volumetric_distance = lighting::kFogMaxVolumetricDistance;
          }) == nullptr);

    // The scene module stores the same settings (it does not link lighting).
    const aurore::world::FogSettings scene_defaults;
    CHECK(scene_defaults.density == defaults.density);
    CHECK(scene_defaults.base_height == defaults.base_height);
    CHECK(scene_defaults.height_falloff == defaults.height_falloff);
    CHECK(scene_defaults.albedo[0] == defaults.albedo.x);
    CHECK(scene_defaults.albedo[1] == defaults.albedo.y);
    CHECK(scene_defaults.albedo[2] == defaults.albedo.z);
    CHECK(scene_defaults.anisotropy == defaults.anisotropy);
    CHECK(scene_defaults.noise_strength == defaults.noise_strength);
    CHECK(scene_defaults.noise_scale == defaults.noise_scale);
    // The fog drifts with the scene wind (ADR-0037 section 5), whose default is the fog's.
    const aurore::world::WindSettings wind_defaults;
    CHECK(wind_defaults.velocity[0] == defaults.wind.x);
    CHECK(wind_defaults.velocity[1] == defaults.wind.y);
    CHECK(wind_defaults.velocity[2] == defaults.wind.z);
    CHECK(scene_defaults.volumetric_distance == defaults.volumetric_distance);
    CHECK(aurore::world::kFogMaxAnisotropy == lighting::kFogMaxAnisotropy);
    CHECK(aurore::world::kFogMinVolumetricDistance == lighting::kFogMinVolumetricDistance);
    CHECK(aurore::world::kFogMaxVolumetricDistance == lighting::kFogMaxVolumetricDistance);
}

TEST_CASE("make_fog_params copies the settings, sets the volume constants and the flag, and "
          "clamps invalid values",
          "[lighting][fog]") {
    FogSettings settings;
    settings.density = 0.05F;
    settings.base_height = -2.0F;
    settings.height_falloff = 0.3F;
    settings.albedo = {0.1F, 0.2F, 0.3F};
    settings.anisotropy = -0.4F;
    settings.noise_strength = 0.25F;
    settings.noise_scale = 4.0F;
    settings.volumetric_distance = 64.0F;
    const FogParams params = lighting::make_fog_params(settings);
    CHECK(params.density == 0.05F);
    CHECK(params.base_height == -2.0F);
    CHECK(params.height_falloff == 0.3F);
    CHECK(params.albedo[0] == 0.1F);
    CHECK(params.albedo[1] == 0.2F);
    CHECK(params.albedo[2] == 0.3F);
    CHECK(params.anisotropy == -0.4F);
    CHECK(params.noise_strength == 0.25F);
    CHECK(params.noise_scale == 4.0F);
    CHECK(params.volumetric_distance == 64.0F);
    CHECK(params.last_volumetric_distance == 64.0F);
    CHECK(params.near_distance == lighting::kFogVolumeNearDistance);
    CHECK(params.slice_count == lighting::kFogVolumeSliceCount);
    CHECK(params.flags == lighting::kFogFlagHasFog);
    CHECK(FogParams{}.flags == 0); // the no-fog placeholder record

    const float nan = std::numeric_limits<float>::quiet_NaN();
    FogSettings bad;
    bad.density = -1.0F;
    bad.albedo = {2.0F, -1.0F, nan};
    bad.anisotropy = 3.0F;
    bad.noise_scale = -5.0F;
    bad.volumetric_distance = 1.0e6F;
    const FogParams clamped = lighting::make_fog_params(bad);
    CHECK(clamped.density == 0.0F);
    CHECK(clamped.albedo[0] == 1.0F);
    CHECK(clamped.albedo[1] == 0.0F);
    CHECK(clamped.albedo[2] == FogSettings{}.albedo.z);
    CHECK(clamped.anisotropy == lighting::kFogMaxAnisotropy);
    CHECK(clamped.noise_scale == FogSettings{}.noise_scale);
    CHECK(clamped.volumetric_distance == lighting::kFogMaxVolumetricDistance);
}

TEST_CASE("the height fog's extinction is constant below the base and exponential above it",
          "[lighting][fog]") {
    const FogParams params = fog(0.04F, 2.0F, 0.25F);
    CHECK(lighting::height_fog_extinction(params, -100.0F) == 0.04F);
    CHECK(lighting::height_fog_extinction(params, 2.0F) == 0.04F);
    // One e-folding height (1 / falloff = 4 m) above the base.
    CHECK(lighting::height_fog_extinction(params, 6.0F) ==
          Approx(0.04F / std::numbers::e_v<float>));
    CHECK(lighting::height_fog_extinction(params, 42.0F) ==
          Approx(0.04F * std::exp(-10.0F)).epsilon(1e-5));
    // A zero falloff is a uniform fog.
    CHECK(lighting::height_fog_extinction(fog(0.04F, 2.0F, 0.0F), 500.0F) == 0.04F);
}

TEST_CASE("the closed-form optical depth matches the closed forms and a fine numerical "
          "integration, including rays crossing the base height",
          "[lighting][fog]") {
    const FogParams params = fog(0.03F, 1.0F, 0.2F);
    const glm::vec3 up{0.0F, 1.0F, 0.0F};
    const glm::vec3 down{0.0F, -1.0F, 0.0F};
    const glm::vec3 horizontal{1.0F, 0.0F, 0.0F};

    // Horizontal rays: extinction at their height times the length.
    CHECK(lighting::height_fog_optical_depth(params, {0.0F, 5.0F, 0.0F}, horizontal, 40.0F) ==
          Approx(lighting::height_fog_extinction(params, 5.0F) * 40.0F));
    CHECK(lighting::height_fog_optical_depth(params, {0.0F, -3.0F, 0.0F}, horizontal, 40.0F) ==
          Approx(0.03F * 40.0F));
    // Straight up from the base: density * (1 - exp(-f L)) / f.
    CHECK(lighting::height_fog_optical_depth(params, {0.0F, 1.0F, 0.0F}, up, 10.0F) ==
          Approx(0.03F * (1.0F - std::exp(-2.0F)) / 0.2F));
    // Straight down onto the base from 11 m: the same integral.
    CHECK(lighting::height_fog_optical_depth(params, {0.0F, 11.0F, 0.0F}, down, 10.0F) ==
          Approx(0.03F * (1.0F - std::exp(-2.0F)) / 0.2F));
    // A zero falloff: density times the length in any direction.
    const FogParams uniform = fog(0.03F, 1.0F, 0.0F);
    CHECK(lighting::height_fog_optical_depth(uniform, {0.0F, 9.0F, 0.0F},
                                             glm::normalize(glm::vec3{1.0F, 2.0F, 0.5F}),
                                             25.0F) == Approx(0.03F * 25.0F));
    // Zero and negative distances.
    CHECK(lighting::height_fog_optical_depth(params, {}, up, 0.0F) == 0.0F);
    CHECK(lighting::height_fog_optical_depth(params, {}, up, -4.0F) == 0.0F);

    // Oblique rays from above, below and across the base, both ways, against a 200k-step march.
    struct Ray {
        glm::vec3 origin;
        glm::vec3 direction;
        float distance;
    };
    const Ray rays[] = {
        {{0.0F, 20.0F, 0.0F}, glm::normalize(glm::vec3{1.0F, -0.4F, 0.3F}), 80.0F},
        {{0.0F, -5.0F, 0.0F}, glm::normalize(glm::vec3{0.2F, 0.7F, 1.0F}), 60.0F},
        {{0.0F, 0.5F, 0.0F}, glm::normalize(glm::vec3{1.0F, 0.05F, 0.0F}), 120.0F},
        {{0.0F, 3.0F, 0.0F}, glm::normalize(glm::vec3{0.0F, -0.1F, 1.0F}), 128.0F},
        {{0.0F, 60.0F, 0.0F}, glm::normalize(glm::vec3{0.3F, -1.0F, 0.0F}), 90.0F},
    };
    for (const Ray& ray : rays) {
        CAPTURE(ray.origin.y, ray.direction.y, ray.distance);
        const double marched =
            marched_optical_depth(params, ray.origin, ray.direction, ray.distance, 200000);
        CHECK(static_cast<double>(lighting::height_fog_optical_depth(
                  params, ray.origin, ray.direction, ray.distance)) ==
              Approx(marched).epsilon(1e-4));
        // Additive over consecutive intervals.
        const float split = ray.distance * 0.37F;
        const float whole =
            lighting::height_fog_optical_depth(params, ray.origin, ray.direction, ray.distance);
        const float parts =
            lighting::height_fog_optical_depth(params, ray.origin, ray.direction, split) +
            lighting::height_fog_optical_depth(params, ray.origin + (ray.direction * split),
                                               ray.direction, ray.distance - split);
        CHECK(parts == Approx(whole).epsilon(1e-5));
    }

    // Near-horizontal rays tend to the horizontal value without cancellation.
    const glm::vec3 grazing = glm::normalize(glm::vec3{1.0F, 1e-7F, 0.0F});
    CHECK(lighting::height_fog_optical_depth(params, {0.0F, 5.0F, 0.0F}, grazing, 40.0F) ==
          Approx(lighting::height_fog_extinction(params, 5.0F) * 40.0F).epsilon(1e-5));
    // Very thin air far above the base stays finite and non-negative.
    const float far_above =
        lighting::height_fog_optical_depth(params, {0.0F, 5000.0F, 0.0F}, down, 4999.0F);
    CHECK(std::isfinite(far_above));
    CHECK(far_above >= 0.0F);
}

TEST_CASE("the Henyey-Greenstein phase is normalised, has mean cosine g and peaks forward",
          "[lighting][fog]") {
    CHECK(lighting::henyey_greenstein_phase(0.0F, 0.3F) == Approx(1.0F / (4.0F * kPi)));
    for (const float g : {-0.7F, -0.2F, 0.0F, 0.3F, 0.8F}) {
        CAPTURE(g);
        // Integrate over the sphere in cos(theta) (the phase is azimuth independent).
        constexpr int kSteps = 200000;
        double integral = 0.0;
        double mean_cosine = 0.0;
        for (int i = 0; i < kSteps; ++i) {
            const double c = -1.0 + ((i + 0.5) * 2.0 / kSteps);
            const double p = lighting::henyey_greenstein_phase(g, static_cast<float>(c));
            const double weight = 2.0 * std::numbers::pi * (2.0 / kSteps);
            integral += p * weight;
            mean_cosine += p * c * weight;
        }
        CHECK(integral == Approx(1.0).epsilon(1e-4));
        CHECK(mean_cosine == Approx(g).margin(1e-4));
        // The peak toward the light: (1 + g) / (4 pi (1 - g)^2).
        CHECK(lighting::henyey_greenstein_phase(g, 1.0F) ==
              Approx((1.0F + g) / (4.0F * kPi * (1.0F - g) * (1.0F - g))));
    }
    // g > 0 scatters forward: more toward the light than away from it.
    CHECK(lighting::henyey_greenstein_phase(0.5F, 1.0F) >
          lighting::henyey_greenstein_phase(0.5F, -1.0F));
    // g is clamped below 1, so the phase stays finite.
    CHECK(std::isfinite(lighting::henyey_greenstein_phase(1.0F, 1.0F)));
}

TEST_CASE("the froxel slices are distributed exponentially from the near to the volumetric "
          "distance",
          "[lighting][fog]") {
    FogSettings settings;
    settings.volumetric_distance = 128.0F;
    const FogParams params = lighting::make_fog_params(settings);
    CHECK(lighting::fog_slice_distance(params, 0.0F) == Approx(0.5F));
    CHECK(lighting::fog_slice_distance(params, 1.0F) == Approx(128.0F));
    CHECK(lighting::fog_slice_distance(params, 0.5F) == Approx(std::sqrt(0.5F * 128.0F)));
    // Clamped outside [0, 1] and below the near distance.
    CHECK(lighting::fog_slice_distance(params, -1.0F) == Approx(0.5F));
    CHECK(lighting::fog_slice_distance(params, 2.0F) == Approx(128.0F));
    CHECK(lighting::fog_slice_coordinate(params, 0.1F) == 0.0F);
    CHECK(lighting::fog_slice_coordinate(params, 1000.0F) == 1.0F);
    for (const float w : {0.0F, 0.1F, 0.37F, 0.5F, 0.9F, 1.0F}) {
        CAPTURE(w);
        CHECK(lighting::fog_slice_coordinate(params, lighting::fog_slice_distance(params, w)) ==
              Approx(w).margin(1e-5));
    }

    // Every slice spans the same depth ratio; slice 0 starts at the camera; the slices tile the
    // ray up to the volumetric distance.
    const std::uint32_t n = params.slice_count;
    REQUIRE(n == 128);
    CHECK(lighting::fog_slice_start(params, 0) == 0.0F);
    CHECK(lighting::fog_slice_end(params, n - 1) == Approx(128.0F));
    const float ratio = std::pow(128.0F / 0.5F, 1.0F / static_cast<float>(n));
    for (std::uint32_t z = 1; z < n; ++z) {
        CAPTURE(z);
        CHECK(lighting::fog_slice_start(params, z) == lighting::fog_slice_end(params, z - 1));
        CHECK(lighting::fog_slice_end(params, z) / lighting::fog_slice_start(params, z) ==
              Approx(ratio).epsilon(1e-4));
    }
}

TEST_CASE("Frostbite's segment integration matches the closed forms of a constant medium",
          "[lighting][fog]") {
    const FogSliceMedium medium{.scattered_radiance = {2.0F, 1.0F, 0.5F}, .extinction = 0.05F};
    // One segment: S / sigma * (1 - exp(-sigma L)), transmittance exp(-sigma L).
    const FogIntegration one = lighting::integrate_fog_segment({}, medium, 30.0F);
    const float t = std::exp(-0.05F * 30.0F);
    CHECK(one.transmittance == Approx(t));
    CHECK(one.inscattering.x == Approx(2.0F / 0.05F * (1.0F - t)));
    CHECK(one.inscattering.z == Approx(0.5F / 0.05F * (1.0F - t)));
    // Splitting a constant medium changes nothing (energy conservation of the closed form).
    FogIntegration split;
    for (int i = 0; i < 7; ++i) {
        split = lighting::integrate_fog_segment(split, medium, 30.0F / 7.0F);
    }
    CHECK(split.transmittance == Approx(one.transmittance).epsilon(1e-5));
    CHECK(split.inscattering.x == Approx(one.inscattering.x).epsilon(1e-5));
    // A zero extinction: S times the length, no attenuation.
    const FogIntegration clear =
        lighting::integrate_fog_segment({}, {.scattered_radiance = {1.0F, 2.0F, 3.0F}}, 4.0F);
    CHECK(clear.transmittance == 1.0F);
    CHECK(clear.inscattering.y == Approx(8.0F));
    // An optically thick segment saturates at S / sigma.
    const FogIntegration thick = lighting::integrate_fog_segment(
        {}, {.scattered_radiance = {3.0F, 3.0F, 3.0F}, .extinction = 10.0F}, 100.0F);
    CHECK(thick.transmittance == Approx(0.0F).margin(1e-12));
    CHECK(thick.inscattering.x == Approx(0.3F));
    // A segment behind an earlier one is attenuated by the earlier transmittance.
    const FogIntegration behind = lighting::integrate_fog_segment(one, medium, 30.0F);
    CHECK(behind.transmittance == Approx(t * t));
    CHECK(behind.inscattering.x == Approx(2.0F / 0.05F * (1.0F - (t * t))));
}

TEST_CASE("an integrated column of a uniform fog matches the closed form at every slice end",
          "[lighting][fog]") {
    const FogParams params = fog(0.02F, 0.0F, 0.0F); // uniform
    const glm::vec3 radiance{1.5F, 1.0F, 0.5F};      // phase-weighted incident radiance
    const glm::vec3 albedo{params.albedo[0], params.albedo[1], params.albedo[2]};
    std::vector<FogSliceMedium> slices(
        params.slice_count, FogSliceMedium{.scattered_radiance = albedo * params.density * radiance,
                                           .extinction = params.density});
    const std::vector<glm::vec4> column = lighting::integrate_fog_column(params, slices);
    REQUIRE(column.size() == params.slice_count);
    for (const std::uint32_t z : {0U, 1U, 10U, 64U, 127U}) {
        CAPTURE(z);
        const float d = lighting::fog_slice_end(params, z);
        const float t = std::exp(-params.density * d);
        CHECK(column[z].w == Approx(t).epsilon(1e-5));
        CHECK(column[z].x == Approx(albedo.x * radiance.x * (1.0F - t)).epsilon(1e-4));
    }
    // Fewer media than slices integrate only those; more are ignored.
    CHECK(lighting::integrate_fog_column(params, std::span(slices).first(5)).size() == 5);
    slices.resize(200);
    CHECK(lighting::integrate_fog_column(params, slices).size() == params.slice_count);
}

TEST_CASE("the analytic height fog equals the finely integrated segments of the same ray",
          "[lighting][fog]") {
    const FogParams params = fog(0.03F, 2.0F, 0.15F);
    const glm::vec3 radiance{2.0F, 1.5F, 1.0F};
    const glm::vec3 albedo{params.albedo[0], params.albedo[1], params.albedo[2]};
    const glm::vec3 origin{0.0F, 6.0F, 0.0F};
    for (const glm::vec3 direction :
         {glm::normalize(glm::vec3{1.0F, -0.08F, 0.2F}),
          glm::normalize(glm::vec3{0.0F, 0.3F, 1.0F}), glm::vec3{1.0F, 0.0F, 0.0F}}) {
        CAPTURE(direction.y);
        const float start = 128.0F;
        const float end = 900.0F;
        const glm::vec4 analytic =
            lighting::analytic_height_fog(params, origin, direction, start, end, radiance);
        // The same ray from `start` integrated in 20k constant segments at their midpoints.
        constexpr int kSteps = 20000;
        const float dt = (end - start) / kSteps;
        FogIntegration state;
        for (int i = 0; i < kSteps; ++i) {
            const float t = start + ((static_cast<float>(i) + 0.5F) * dt);
            const float sigma =
                lighting::height_fog_extinction(params, origin.y + (direction.y * t));
            state = lighting::integrate_fog_segment(
                state, {.scattered_radiance = albedo * sigma * radiance, .extinction = sigma}, dt);
        }
        CHECK(analytic.w == Approx(state.transmittance).epsilon(1e-3));
        CHECK(analytic.x == Approx(state.inscattering.x).epsilon(1e-3));
        CHECK(analytic.z == Approx(state.inscattering.z).epsilon(1e-3));
    }
    // An empty interval has no fog.
    const glm::vec4 empty =
        lighting::analytic_height_fog(params, origin, {1.0F, 0.0F, 0.0F}, 50.0F, 50.0F, radiance);
    CHECK(empty.w == 1.0F);
    CHECK(empty.x == 0.0F);
}

TEST_CASE("the injection samples every froxel inside its slice", "[lighting][fog]") {
    const FogParams params = lighting::make_fog_params(FogSettings{.volumetric_distance = 200.0F});
    for (std::uint32_t z = 0; z < params.slice_count; ++z) {
        CAPTURE(z);
        const float at = lighting::fog_froxel_distance(params, z);
        CHECK(at >= lighting::fog_slice_start(params, z));
        CHECK(at <= lighting::fog_slice_end(params, z));
        CHECK(lighting::fog_slice_coordinate(params, at) ==
              Approx((static_cast<float>(z) + 0.5F) / static_cast<float>(params.slice_count))
                  .margin(1e-5));
    }
}

TEST_CASE("a froxel's medium is the height fog lit by the shadowed sun's phase and the sky's mean",
          "[lighting][fog]") {
    // 0036:T002 (ADR-0034 section 4): the injection pass's CPU reference.
    FogParams params = fog(0.02F, 1.0F, 0.5F);
    params.albedo[0] = 0.9F;
    params.albedo[1] = 0.8F;
    params.albedo[2] = 0.7F;
    params.anisotropy = 0.6F;
    const glm::vec3 sun_travel = glm::normalize(glm::vec3(0.3F, -0.5F, -1.0F));
    const glm::vec3 sun{100000.0F, 90000.0F, 80000.0F};
    const glm::vec3 sky{3000.0F, 4000.0F, 6000.0F};
    const glm::vec3 position{2.0F, 3.0F, -5.0F};
    const glm::vec3 view = glm::normalize(position);
    const glm::vec3 albedo{0.9F, 0.8F, 0.7F};

    const lighting::FogSliceMedium lit =
        lighting::fog_point_medium(params, position, view, sun_travel, sun, 1.0F, sky);
    const float extinction = lighting::height_fog_extinction(params, position.y);
    CHECK(lit.extinction == Approx(extinction));
    CHECK(extinction == Approx(0.02F * std::exp(-0.5F * 2.0F)));
    const float phase =
        lighting::henyey_greenstein_phase(params.anisotropy, glm::dot(view, -sun_travel));
    for (int c = 0; c < 3; ++c) {
        CAPTURE(c);
        CHECK(lit.scattered_radiance[c] ==
              Approx(albedo[c] * extinction * ((sun[c] * phase) + sky[c])).epsilon(1e-5));
    }

    // Fully shadowed: only the sky remains; half visible: half the sun.
    const lighting::FogSliceMedium shadowed =
        lighting::fog_point_medium(params, position, view, sun_travel, sun, 0.0F, sky);
    const lighting::FogSliceMedium half =
        lighting::fog_point_medium(params, position, view, sun_travel, sun, 0.5F, sky);
    for (int c = 0; c < 3; ++c) {
        CHECK(shadowed.scattered_radiance[c] == Approx(albedo[c] * extinction * sky[c]));
        CHECK(half.scattered_radiance[c] ==
              Approx(albedo[c] * extinction * ((0.5F * sun[c] * phase) + sky[c])).epsilon(1e-5));
    }
    CHECK(shadowed.extinction == lit.extinction);

    // Forward scattering: looking toward the sun scatters more than looking away from it.
    const lighting::FogSliceMedium toward =
        lighting::fog_point_medium(params, position, -sun_travel, sun_travel, sun, 1.0F, {});
    const lighting::FogSliceMedium away =
        lighting::fog_point_medium(params, position, sun_travel, sun_travel, sun, 1.0F, {});
    CHECK(toward.scattered_radiance.x > 10.0F * away.scattered_radiance.x);

    // No fog where the density is zero.
    const lighting::FogSliceMedium clear = lighting::fog_point_medium(
        fog(0.0F, 0.0F, 0.1F), position, view, sun_travel, sun, 1.0F, sky);
    CHECK(clear.extinction == 0.0F);
    CHECK(clear.scattered_radiance == glm::vec3(0.0F));
}

// --- 0036:T002a: the temporal jitter, the reprojection, the history rules and the noise ----------

TEST_CASE("the slice jitter is a base-2 Halton sequence inside the slice", "[lighting][fog]") {
    CHECK(lighting::fog_halton(1, 2) == 0.5F);
    CHECK(lighting::fog_halton(2, 2) == 0.25F);
    CHECK(lighting::fog_halton(3, 2) == 0.75F);
    CHECK(lighting::fog_halton(1, 3) == Approx(1.0F / 3.0F));
    CHECK(lighting::fog_halton(5, 3) == Approx(7.0F / 9.0F));
    CHECK(lighting::fog_halton(7, 1) == 0.0F); // no base below 2

    CHECK(lighting::fog_frame_jitter(0) == 0.5F);
    CHECK(lighting::fog_frame_jitter(lighting::kFogJitterSequenceLength) == 0.5F); // it repeats
    CHECK(lighting::fog_frame_jitter(1) == 0.25F);

    const FogParams params = fog(0.02F, 0.0F, 0.1F);
    for (std::uint64_t frame = 0; frame < lighting::kFogJitterSequenceLength; ++frame) {
        const float jitter = lighting::fog_frame_jitter(frame);
        CAPTURE(frame);
        CHECK(jitter > 0.0F);
        CHECK(jitter < 1.0F);
        for (const std::uint32_t z : {0U, 17U, 127U}) {
            const float distance = lighting::fog_froxel_distance(params, z, jitter);
            CHECK(distance >= lighting::fog_slice_start(params, z));
            CHECK(distance <= lighting::fog_slice_end(params, z));
        }
    }
    // The centre form is the jitter 0.5.
    CHECK(lighting::fog_froxel_distance(params, 40) ==
          lighting::fog_froxel_distance(params, 40, 0.5F));
}

namespace {

aurore::core::Camera test_camera(const glm::vec3& position, const glm::vec3& target) {
    aurore::core::Camera camera;
    camera.position = position;
    camera.target = target;
    camera.aspect = 16.0F / 9.0F;
    camera.near_plane = 0.1F;
    camera.far_plane = 500.0F;
    return camera;
}

lighting::FogViewRays rays_of(const aurore::core::Camera& camera) {
    return lighting::fog_view_rays(glm::inverse(camera.view_projection()), camera.position);
}

// Where `point` projects in `camera`'s view, through its matrices: uv in [0, 1]^2.
glm::vec2 projected_uv(const aurore::core::Camera& camera, const glm::vec3& point) {
    const glm::vec4 clip = camera.view_projection() * glm::vec4(point, 1.0F);
    return ((glm::vec2(clip) / clip.w) * 0.5F) + 0.5F;
}

} // namespace

TEST_CASE("the fog's view rays reproduce the camera's unprojected columns", "[lighting][fog]") {
    const aurore::core::Camera camera = test_camera({3.0F, 2.0F, 5.0F}, {-1.0F, 1.0F, -4.0F});
    const lighting::FogViewRays rays = rays_of(camera);
    const glm::mat4 inverse_view_projection = glm::inverse(camera.view_projection());
    for (const glm::vec2 uv : {glm::vec2(0.5F, 0.5F), glm::vec2(0.0625F, 0.9375F),
                               glm::vec2(1.0F, 0.0F), glm::vec2(0.3F, 0.7F)}) {
        CAPTURE(uv.x, uv.y);
        const glm::vec4 point = inverse_view_projection * glm::vec4((uv * 2.0F) - 1.0F, 0.5F, 1.0F);
        const glm::vec3 expected = glm::normalize((glm::vec3(point) / point.w) - camera.position);
        const glm::vec3 direction = lighting::fog_column_direction(rays, uv);
        CHECK(glm::length(direction - expected) < 1e-4F);
        // The column projects back to its own uv.
        const glm::vec2 back = projected_uv(camera, camera.position + (direction * 10.0F));
        CHECK(back.x == Approx(uv.x).margin(1e-4));
        CHECK(back.y == Approx(uv.y).margin(1e-4));
    }
    // The centre ray is the view direction.
    CHECK(glm::dot(glm::normalize(rays.centre), glm::normalize(camera.target - camera.position)) ==
          Approx(1.0F));
}

TEST_CASE("a point reprojects to its coordinate in the previous camera's volume, or is rejected",
          "[lighting][fog]") {
    const FogParams params = fog(0.02F, 0.0F, 0.1F); // volumetric distance 128 m
    const aurore::core::Camera previous = test_camera({0.0F, 2.0F, 0.0F}, {0.0F, 2.0F, -10.0F});
    const lighting::FogViewRays previous_rays = rays_of(previous);
    const glm::mat3 to_previous = lighting::fog_reprojection_matrix(previous_rays);

    // A static camera: the froxel centre comes back to its own texel centre.
    const glm::vec2 uv{(3.0F + 0.5F) / 8.0F, (5.0F + 0.5F) / 8.0F};
    const std::uint32_t z = 60;
    const glm::vec3 point = previous.position + (lighting::fog_column_direction(previous_rays, uv) *
                                                 lighting::fog_froxel_distance(params, z));
    const std::optional<glm::vec3> same =
        lighting::fog_reproject(params, to_previous, previous.position, point);
    REQUIRE(same.has_value());
    CHECK(same->x == Approx(uv.x).margin(1e-4));
    CHECK(same->y == Approx(uv.y).margin(1e-4));
    CHECK(same->z == Approx((static_cast<float>(z) + 0.5F) / 128.0F).margin(1e-4));

    // Any point in view: the previous camera's own projection and distance.
    const glm::vec3 elsewhere{1.5F, 3.0F, -20.0F};
    const std::optional<glm::vec3> moved =
        lighting::fog_reproject(params, to_previous, previous.position, elsewhere);
    REQUIRE(moved.has_value());
    const glm::vec2 expected_uv = projected_uv(previous, elsewhere);
    CHECK(moved->x == Approx(expected_uv.x).margin(1e-4));
    CHECK(moved->y == Approx(expected_uv.y).margin(1e-4));
    CHECK(moved->z ==
          Approx(lighting::fog_slice_coordinate(params, glm::length(elsewhere - previous.position)))
              .margin(1e-5));

    // Rejected: behind the camera, outside its view, beyond the volumetric distance.
    CHECK_FALSE(lighting::fog_reproject(params, to_previous, previous.position, {0.0F, 2.0F, 5.0F})
                    .has_value());
    CHECK_FALSE(
        lighting::fog_reproject(params, to_previous, previous.position, {30.0F, 2.0F, -5.0F})
            .has_value());
    CHECK_FALSE(
        lighting::fog_reproject(params, to_previous, previous.position, {0.0F, 2.0F, -200.0F})
            .has_value());

    // A degenerate camera falls back to the identity rather than dividing by zero.
    const glm::mat3 degenerate =
        lighting::fog_reprojection_matrix({.centre = glm::vec3(0.0F), .right = glm::vec3(0.0F)});
    CHECK(degenerate == glm::mat3(1.0F));
}

TEST_CASE("the temporal blend keeps kFogHistoryWeight of the new frame", "[lighting][fog]") {
    const glm::vec4 history{1.0F, 2.0F, 3.0F, 0.5F};
    const glm::vec4 current{3.0F, 2.0F, 1.0F, 1.5F};
    const glm::vec4 blended =
        lighting::fog_temporal_blend(history, current, lighting::kFogHistoryWeight);
    for (int c = 0; c < 4; ++c) {
        CHECK(blended[c] ==
              Approx(history[c] + (lighting::kFogHistoryWeight * (current[c] - history[c]))));
    }
    CHECK(lighting::fog_temporal_blend(history, current, 1.0F) == current);
    CHECK(lighting::fog_temporal_blend(history, current, 7.0F) == current); // clamped
    CHECK(lighting::fog_temporal_blend(history, current, 0.0F) == history);
}

TEST_CASE("the fog history is usable only while nothing it depends on changed", "[lighting][fog]") {
    const lighting::FogHistoryKey key{.ev100 = 15.0F,
                                      .width = 240,
                                      .height = 135,
                                      .camera_position = {0.0F, 2.0F, 0.0F},
                                      .camera_forward = {0.0F, 0.0F, -1.0F}};
    CHECK(lighting::fog_history_usable(key, key, false));
    CHECK_FALSE(lighting::fog_history_usable(key, key, true)); // reset requested
    CHECK_FALSE(lighting::fog_history_usable(std::nullopt, key, false));

    lighting::FogHistoryKey changed = key;
    changed.ev100 = 14.0F;
    CHECK_FALSE(lighting::fog_history_usable(key, changed, false));
    changed = key;
    changed.width = 241;
    CHECK_FALSE(lighting::fog_history_usable(key, changed, false));

    // Moving and turning: within the cut thresholds the history stays.
    changed = key;
    changed.camera_position.x += lighting::kFogHistoryCutDistance * 0.9F;
    CHECK(lighting::fog_history_usable(key, changed, false));
    changed.camera_position.x = lighting::kFogHistoryCutDistance * 1.1F;
    CHECK_FALSE(lighting::fog_history_usable(key, changed, false));
    changed = key;
    changed.camera_forward = glm::normalize(glm::vec3(0.4F, 0.0F, -1.0F)); // about 22 degrees
    CHECK(lighting::fog_history_usable(key, changed, false));
    changed.camera_forward = glm::normalize(glm::vec3(1.0F, 0.0F, -1.0F)); // 45 degrees
    CHECK_FALSE(lighting::fog_history_usable(key, changed, false));
}

TEST_CASE("the fog noise tiles, stays below one, is continuous and averages one half",
          "[lighting][fog]") {
    const auto period = static_cast<float>(lighting::kFogNoisePeriod);
    double sum = 0.0;
    int count = 0;
    float low = 1.0F;
    float high = 0.0F;
    for (int i = 0; i < 4000; ++i) {
        // A deterministic scatter of points over a few periods.
        const glm::vec3 p{std::fmod(static_cast<float>(i) * 0.7548777F, 3.0F * period) - period,
                          std::fmod(static_cast<float>(i) * 0.5698403F, 2.0F * period),
                          std::fmod(static_cast<float>(i) * 1.3247179F, period) - 5.0F};
        const float n = lighting::fog_noise(p);
        REQUIRE(n >= 0.0F);
        REQUIRE(n < 1.0F);
        low = std::min(low, n);
        high = std::max(high, n);
        sum += n;
        ++count;
        // Tiling along every axis.
        CHECK(lighting::fog_noise(p + glm::vec3(period, 0.0F, 0.0F)) == Approx(n).margin(1e-5));
        CHECK(lighting::fog_noise(p - glm::vec3(0.0F, period, 0.0F)) == Approx(n).margin(1e-5));
        CHECK(lighting::fog_noise(p + glm::vec3(0.0F, 0.0F, 2.0F * period)) ==
              Approx(n).margin(1e-5));
        // Continuous: a small step changes it little (the fade's slope is at most 15/8 per axis).
        CHECK(std::abs(lighting::fog_noise(p + glm::vec3(1e-3F)) - n) < 0.01F);
    }
    CHECK(sum / count == Approx(0.5).margin(0.05));
    CHECK(low < 0.2F);
    CHECK(high > 0.8F);
    // At a lattice corner the noise is the corner's value, the same on every period.
    CHECK(lighting::fog_noise({2.0F, 3.0F, 4.0F}) == lighting::fog_noise({34.0F, -29.0F, 68.0F}));
}

TEST_CASE("the noise drifts with the wind, wrapped to its period, and modulates the density",
          "[lighting][fog]") {
    FogSettings settings;
    settings.noise_strength = 0.6F;
    settings.noise_scale = 4.0F;
    settings.wind = {3.0F, 0.0F, -2.0F};
    const FogParams params = lighting::make_fog_params(settings);

    const auto drift = [&](const glm::dvec3& from, double seconds) {
        return lighting::fog_noise_drift_after(from, settings, seconds);
    };
    const glm::dvec3 still{0.0};
    CHECK(drift(still, 0.0) == still);
    const glm::vec3 offset(drift(still, 10.0));
    CHECK(offset.x == Approx(7.5F)); // 3 * 10 / 4
    CHECK(offset.y == 0.0F);
    CHECK(offset.z == Approx(27.0F)); // -2 * 10 / 4 = -5, wrapped into [0, 32)
    // Time that goes back, as when Play starts, or that is no number moves nothing.
    CHECK(drift(glm::dvec3(offset), -4.0) == glm::dvec3(offset));
    CHECK(drift(glm::dvec3(offset), std::numeric_limits<double>::quiet_NaN()) ==
          glm::dvec3(offset));
    // Many small steps are one long one, and another wind goes on from where the last one left.
    glm::dvec3 steps{0.0};
    for (int i = 0; i < 1000; ++i) {
        steps = drift(steps, 0.01);
    }
    CHECK(steps.x == Approx(7.5));
    CHECK(steps.z == Approx(27.0));
    FogSettings turned = settings;
    turned.wind = {-30.0F, 0.0F, 0.0F};
    CHECK(lighting::fog_noise_drift_after(steps, turned, 0.1).x == Approx(6.75));
    // A long session keeps the offset in range and on the same lattice phase.
    const double long_time = 1.0e7 + 10.0;
    const glm::vec3 late = glm::vec3(drift(still, long_time));
    for (int c = 0; c < 3; ++c) {
        CHECK(late[c] >= 0.0F);
        CHECK(late[c] < static_cast<float>(lighting::kFogNoisePeriod));
    }
    CHECK(late.x == Approx(std::fmod(3.0 * long_time / 4.0, 32.0)).margin(1e-3));

    // The density factor: the noise mapped to [1 - strength, 1 + strength].
    const glm::vec3 position{5.0F, 1.0F, -3.0F};
    const float n = lighting::fog_noise((position / settings.noise_scale) - offset);
    const float modulation = lighting::fog_density_modulation(params, position, offset);
    CHECK(modulation == Approx(1.0F + (0.6F * ((2.0F * n) - 1.0F))));
    CHECK(modulation >= 0.4F);
    CHECK(modulation <= 1.6F);
    // The wind carries the pattern: a point moved with the drift sees the earlier value.
    const glm::vec3 drifted = position + (settings.wind * 10.0F);
    CHECK(lighting::fog_density_modulation(params, drifted, offset) ==
          Approx(lighting::fog_density_modulation(params, position, glm::vec3(0.0F))).margin(1e-4));

    // No noise: strength 0 leaves the density alone.
    settings.noise_strength = 0.0F;
    CHECK(lighting::fog_density_modulation(lighting::make_fog_params(settings), position, offset) ==
          1.0F);

    // The froxel medium scales its extinction (and so its scattering) by the modulation.
    const FogParams lit = fog(0.05F, 0.0F, 0.1F);
    const glm::vec3 sun{100.0F};
    const FogSliceMedium plain = lighting::fog_point_medium(
        lit, position, {0.0F, 0.0F, -1.0F}, {0.0F, -1.0F, 0.0F}, sun, 1.0F, glm::vec3(1.0F));
    const FogSliceMedium thick = lighting::fog_point_medium(
        lit, position, {0.0F, 0.0F, -1.0F}, {0.0F, -1.0F, 0.0F}, sun, 1.0F, glm::vec3(1.0F), 1.5F);
    CHECK(thick.extinction == Approx(1.5F * plain.extinction));
    CHECK(thick.scattered_radiance.x == Approx(1.5F * plain.scattered_radiance.x));
}

// --- 0036:T002b: point lights in the fog -----------------------------------------------------

TEST_CASE("the froxel's cluster cell is the lit shader's screen tile by logarithmic depth slice",
          "[lighting][fog]") {
    using lighting::kClusterGridX;
    using lighting::kClusterGridY;
    using lighting::kClusterGridZ;
    constexpr float kNear = 0.1F;
    constexpr float kFar = 1000.0F;
    const auto index = [](std::uint32_t x, std::uint32_t y, std::uint32_t slice) {
        return x + (y * kClusterGridX) + (slice * kClusterGridX * kClusterGridY);
    };
    // The corners, clamped into the grid.
    CHECK(lighting::fog_cluster_index({0.0F, 0.0F}, kNear, kNear, kFar) == 0);
    CHECK(lighting::fog_cluster_index({1.0F, 1.0F}, kFar, kNear, kFar) ==
          index(kClusterGridX - 1, kClusterGridY - 1, kClusterGridZ - 1));
    CHECK(lighting::fog_cluster_index({-0.1F, 1.5F}, 2.0F * kFar, kNear, kFar) ==
          index(0, kClusterGridY - 1, kClusterGridZ - 1));
    CHECK(lighting::fog_cluster_index({0.5F, 0.5F}, 0.01F, kNear, kFar) ==
          index(kClusterGridX / 2, kClusterGridY / 2, 0));
    // Just past a slice boundary near * (far / near)^(s / Z) lies in slice s.
    for (std::uint32_t slice = 1; slice < kClusterGridZ; ++slice) {
        CAPTURE(slice);
        const float boundary =
            kNear * std::pow(kFar / kNear, static_cast<float>(slice) / kClusterGridZ);
        CHECK(lighting::fog_cluster_index({0.0F, 0.0F}, boundary * 1.001F, kNear, kFar) ==
              index(0, 0, slice));
        CHECK(lighting::fog_cluster_index({0.0F, 0.0F}, boundary * 0.999F, kNear, kFar) ==
              index(0, 0, slice - 1));
    }
    // A degenerate depth range keeps slice 0.
    CHECK(lighting::fog_cluster_index({0.3F, 0.7F}, 5.0F, 1.0F, 1.0F) ==
          lighting::fog_cluster_index({0.3F, 0.7F}, 0.0F, 1.0F, 1.0F));
}

TEST_CASE("every froxel lies inside the bounds the culling pass gives its cluster cell",
          "[lighting][fog]") {
    // light_culling.comp.slang's view-space box of cluster (x, y, slice), with its screen-y flip:
    // a light is listed for the cell when its range reaches that box, so the froxel must lie in it.
    aurore::core::Camera camera;
    camera.position = {2.0F, 3.0F, 9.0F};
    camera.target = {-1.0F, 1.0F, 0.0F};
    camera.aspect = 16.0F / 9.0F;
    camera.near_plane = 0.1F;
    camera.far_plane = 300.0F;
    const lighting::FogViewRays rays =
        lighting::fog_view_rays(glm::inverse(camera.view_projection()), camera.position);
    const FogParams params = lighting::make_fog_params(FogSettings{.volumetric_distance = 128.0F});
    const glm::mat4 view = camera.view();
    const glm::vec3 forward = glm::normalize(rays.centre);
    const float tan_y = std::tan(camera.fov_radians * 0.5F);
    const float tan_x = tan_y * camera.aspect;
    constexpr std::uint32_t kWidth = 240;
    constexpr std::uint32_t kHeight = 135;
    std::uint32_t checked = 0;
    for (const std::uint32_t y : {0U, 17U, 67U, 100U, kHeight - 1}) {
        for (const std::uint32_t x : {0U, 31U, 120U, 200U, kWidth - 1}) {
            const glm::vec2 uv = (glm::vec2(static_cast<float>(x), static_cast<float>(y)) + 0.5F) /
                                 glm::vec2(kWidth, kHeight);
            const glm::vec3 direction = lighting::fog_column_direction(rays, uv);
            for (const std::uint32_t z : {0U, 5U, 40U, 90U, 127U}) {
                CAPTURE(x, y, z);
                const glm::vec3 position =
                    camera.position + (direction * lighting::fog_froxel_distance(params, z));
                const float view_z = glm::dot(position - camera.position, forward);
                const std::uint32_t cell =
                    lighting::fog_cluster_index(uv, view_z, camera.near_plane, camera.far_plane);
                const std::uint32_t tile_x = cell % lighting::kClusterGridX;
                const std::uint32_t tile_y =
                    (cell / lighting::kClusterGridX) % lighting::kClusterGridY;
                const std::uint32_t slice =
                    cell / (lighting::kClusterGridX * lighting::kClusterGridY);
                const auto slice_z = [&](std::uint32_t s) {
                    return camera.near_plane *
                           std::pow(camera.far_plane / camera.near_plane,
                                    static_cast<float>(s) / lighting::kClusterGridZ);
                };
                const auto ndc = [](std::uint32_t tile, std::uint32_t count) {
                    return (static_cast<float>(tile) / static_cast<float>(count) * 2.0F) - 1.0F;
                };
                glm::vec3 low(std::numeric_limits<float>::max());
                glm::vec3 high(std::numeric_limits<float>::lowest());
                for (const float depth : {slice_z(slice), slice_z(slice + 1)}) {
                    for (const float u : {ndc(tile_x, lighting::kClusterGridX),
                                          ndc(tile_x + 1, lighting::kClusterGridX)}) {
                        for (const float v : {ndc(tile_y, lighting::kClusterGridY),
                                              ndc(tile_y + 1, lighting::kClusterGridY)}) {
                            const glm::vec3 corner{u * tan_x * depth, -v * tan_y * depth, -depth};
                            low = glm::min(low, corner);
                            high = glm::max(high, corner);
                        }
                    }
                }
                const glm::vec3 view_position = glm::vec3(view * glm::vec4(position, 1.0F));
                const float tolerance = 1e-3F * std::max(1.0F, view_z);
                CHECK(glm::all(glm::greaterThanEqual(view_position, low - tolerance)));
                CHECK(glm::all(glm::lessThanEqual(view_position, high + tolerance)));
                ++checked;
            }
        }
    }
    CHECK(checked == 125);
}

TEST_CASE("a point light's falloff is the lit shader's windowed inverse square",
          "[lighting][fog]") {
    CHECK(lighting::point_light_attenuation(0.0F, 10.0F) == Approx(1.0F));
    CHECK(lighting::point_light_attenuation(10.0F, 10.0F) == 0.0F);
    CHECK(lighting::point_light_attenuation(25.0F, 10.0F) == 0.0F);
    const float half = (1.0F - 0.0625F) * (1.0F - 0.0625F) / 26.0F; // d = 5 of a 10 m range
    CHECK(lighting::point_light_attenuation(5.0F, 10.0F) == Approx(half));
    // Far inside a large range it is the plain 1 / (d^2 + 1).
    CHECK(lighting::point_light_attenuation(10.0F, 1.0e4F) == Approx(1.0F / 101.0F).epsilon(1e-6));
}

TEST_CASE("a point light scatters in the fog with its candela, falloff and the phase",
          "[lighting][fog]") {
    const FogParams params =
        lighting::make_fog_params(FogSettings{.density = 0.1F, .anisotropy = 0.6F});
    lighting::LightData lamp{};
    lamp.type = static_cast<std::uint32_t>(lighting::LightType::Point);
    lamp.position_or_direction[0] = 0.0F;
    lamp.position_or_direction[1] = 1.0F;
    lamp.position_or_direction[2] = -5.0F;
    lamp.range = 12.0F;
    lamp.color[0] = 1.0F;
    lamp.color[1] = 0.5F;
    lamp.color[2] = 0.25F;
    lamp.intensity = 800.0F; // cd
    const glm::vec3 position{0.0F, 1.0F, 0.0F};

    // Looking at the lamp through the point: the forward peak.
    const glm::vec3 toward{0.0F, 0.0F, -1.0F};
    const glm::vec3 peak = lighting::fog_light_radiance(params, lamp, position, toward);
    const float expected = 800.0F * lighting::point_light_attenuation(5.0F, 12.0F) *
                           lighting::henyey_greenstein_phase(0.6F, 1.0F);
    CHECK(peak.x == Approx(expected));
    CHECK(peak.y == Approx(0.5F * expected));
    CHECK(peak.z == Approx(0.25F * expected));
    // Looking away from it: the backward phase, much dimmer for g > 0.
    const glm::vec3 back = lighting::fog_light_radiance(params, lamp, position, -toward);
    CHECK(back.x == Approx(800.0F * lighting::point_light_attenuation(5.0F, 12.0F) *
                           lighting::henyey_greenstein_phase(0.6F, -1.0F)));
    CHECK(back.x < 0.1F * peak.x);
    // Out of range, or not a point light: nothing.
    lighting::LightData far_lamp = lamp;
    far_lamp.position_or_direction[2] = -20.0F;
    CHECK(lighting::fog_light_radiance(params, far_lamp, position, toward) == glm::vec3(0.0F));
    lighting::LightData sun = lamp;
    sun.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    CHECK(lighting::fog_light_radiance(params, sun, position, toward) == glm::vec3(0.0F));

    // The medium adds it to the incident radiance, scattered by albedo * extinction.
    const glm::vec3 up{0.0F, 1.0F, 0.0F};
    const FogSliceMedium without = lighting::fog_point_medium(
        params, position, toward, -up, glm::vec3(0.0F), 1.0F, glm::vec3(0.0F));
    const FogSliceMedium with = lighting::fog_point_medium(
        params, position, toward, -up, glm::vec3(0.0F), 1.0F, glm::vec3(0.0F), 1.0F, peak);
    CHECK(without.scattered_radiance == glm::vec3(0.0F));
    CHECK(with.extinction == without.extinction);
    const glm::vec3 albedo{params.albedo[0], params.albedo[1], params.albedo[2]};
    const glm::vec3 scattered = albedo * with.extinction * peak;
    CHECK(with.scattered_radiance.x == Approx(scattered.x));
    CHECK(with.scattered_radiance.y == Approx(scattered.y));
    CHECK(with.scattered_radiance.z == Approx(scattered.z));
}
TEST_CASE("a spot's beam in the fog has the edge of its light and its own strength",
          "[lighting][fog]") {
    const FogParams params =
        lighting::make_fog_params(FogSettings{.density = 0.1F, .anisotropy = 0.4F});
    lighting::LightData spot{}; // at 8 m, shining down
    spot.type = static_cast<std::uint32_t>(lighting::LightType::Spot);
    spot.position_or_direction[1] = 8.0F;
    spot.direction[1] = -1.0F;
    spot.range = 20.0F;
    spot.color[0] = spot.color[1] = spot.color[2] = 1.0F;
    spot.intensity = 500.0F;
    const lighting::SpotCone cone = lighting::spot_cone(20.0F, 40.0F);
    spot.cone_scale = cone.scale;
    spot.cone_offset = cone.offset;
    lighting::LightData lamp = spot;
    lamp.type = static_cast<std::uint32_t>(lighting::LightType::Point);

    const glm::vec3 view{0.0F, 0.0F, -1.0F};
    for (const float degrees : {0.0F, 9.0F, 12.0F, 15.0F, 19.0F, 21.0F, 60.0F, 180.0F}) {
        INFO(degrees << " degrees from the axis");
        const float angle = glm::radians(degrees);
        const glm::vec3 place{5.0F * std::sin(angle), 8.0F - (5.0F * std::cos(angle)), 0.0F};
        const float beam = lighting::fog_light_radiance(params, spot, place, view).x;
        const float glow = lighting::fog_light_radiance(params, lamp, place, view).x;
        const glm::vec3 toward_light{-std::sin(angle), std::cos(angle), 0.0F};
        // The share of a point light is the falloff that the surfaces have.
        CHECK(beam ==
              Approx(glow * lighting::spot_light_falloff(spot, toward_light)).margin(1e-5 * glow));
        CHECK((beam > 0.0F) == (degrees < 20.0F));
        if (degrees < 10.0F) {
            CHECK(beam == Approx(glow));
        }
    }

    // The strength scales the fog's light, of both types, and not what a particle takes.
    const glm::vec3 below{0.0F, 3.0F, 0.0F};
    for (lighting::LightData light : {spot, lamp}) {
        const glm::vec3 whole = lighting::fog_light_radiance(params, light, below, view);
        const glm::vec3 particle =
            lighting::punctual_light_scattering(light, params.anisotropy, below, view);
        CHECK(whole == particle);
        light.fog_strength = 0.0F;
        CHECK(lighting::fog_light_radiance(params, light, below, view) == glm::vec3(0.0F));
        light.fog_strength = 2.5F;
        CHECK(lighting::fog_light_radiance(params, light, below, view).x == Approx(2.5F * whole.x));
        CHECK(lighting::punctual_light_scattering(light, params.anisotropy, below, view) ==
              particle);
    }
}

TEST_CASE("a camera's view rays do not depend on where it is", "[lighting][fog]") {
    aurore::core::Camera camera;
    camera.position = {0.0F, 0.0F, 0.0F};
    camera.target = {8.0F, -2.0F, 4.0F};
    const lighting::FogViewRays low = lighting::fog_view_rays(camera);
    const lighting::FogViewRays from_matrix =
        lighting::fog_view_rays(glm::inverse(camera.view_projection()), camera.position);
    CHECK(glm::distance(low.centre, from_matrix.centre) < 1e-6F);
    CHECK(glm::distance(low.up, from_matrix.up) < 1e-6F);

    const glm::vec3 height(0.0F, 4096.0F, 0.0F);
    camera.position += height;
    camera.target += height;
    const lighting::FogViewRays high = lighting::fog_view_rays(camera);
    CHECK(high.position == height);
    CHECK(glm::distance(low.centre, high.centre) < 1e-6F);
    CHECK(glm::distance(low.right, high.right) < 1e-6F);
    CHECK(glm::distance(low.up, high.up) < 1e-6F);
}
