#include "environment_state.hpp"

#include <aurore/core/logging.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <utility>

namespace aurore::editor {

EnvironmentState::EnvironmentState(rhi::Device& device, editor::SceneAssets& assets,
                                   std::filesystem::path shader_directory)
    : device_(device), assets_(assets), shader_directory_(std::move(shader_directory)) {}

EnvironmentState::~EnvironmentState() {
    release();
}

void EnvironmentState::release() noexcept {
    map_.reset();
    built_asset_ = core::AssetId::null();
}

void EnvironmentState::scene_replaced() noexcept {
    failed_asset_ = core::AssetId::null();
}

void EnvironmentState::fail(const core::AssetId& asset, std::string cause) {
    failed_asset_ = asset;
    status_ = {.state = EnvironmentStatus::State::Failed, .message = cause};
    AURORE_LOG_WARN("Editor",
                    "Scene environment {} is not used: {} (the constant ambient light "
                    "stays; the scene keeps the reference)",
                    asset.to_string(), cause);
}

void EnvironmentState::sync(const scene_io::Scene& scene) {
    const std::optional<world::EnvironmentSettings>& wanted = scene.environment();
    if (!wanted.has_value()) {
        release();
        failed_asset_ = core::AssetId::null();
        status_ = {};
        return;
    }
    if (map_.has_value() && built_asset_ == wanted->asset) {
        return; // already built for this asset; intensity and yaw are read in frame()
    }
    if (!failed_asset_.is_null() && failed_asset_ == wanted->asset) {
        return; // reported once already
    }
    release();

    const assets::ResolveResult resolved = assets_.resolve_environment(wanted->asset);
    if (!resolved.ok()) {
        fail(wanted->asset,
             std::string(assets::to_string(resolved.status)) + ": " + resolved.detail);
        return;
    }
    const editor::ResidentEnvironment* resident = assets_.find_environment(wanted->asset);
    if (resident == nullptr) {
        fail(wanted->asset, "the resolved environment is not resident");
        return;
    }

    try {
        if (builder_ == nullptr) {
            builder_ =
                std::make_unique<scene_renderer::EnvironmentBuilder>(device_, shader_directory_);
        }
        scene_renderer::EnvironmentBuildResult built =
            builder_->build({.rgb = resident->image.rgb,
                             .width = resident->image.width,
                             .height = resident->image.height});
        if (!built.map.has_value()) {
            fail(wanted->asset, built.error);
            return;
        }
        map_ = std::move(built.map);
        built_asset_ = wanted->asset;
        failed_asset_ = core::AssetId::null();
        status_ = {.state = EnvironmentStatus::State::Ready, .message = {}};
        AURORE_LOG_INFO("Editor",
                        "Scene environment {} built: {} compute jobs, {:.1f} ms, source cube {} px",
                        wanted->asset.to_string(), built.stats.jobs, built.stats.job_milliseconds,
                        built.stats.source_face_size);
    } catch (const std::exception& ex) {
        release();
        fail(wanted->asset, ex.what());
    }
}

scene_renderer::EnvironmentFrame EnvironmentState::frame(const scene_io::Scene& scene) const {
    scene_renderer::EnvironmentFrame frame;
    const std::optional<world::EnvironmentSettings>& wanted = scene.environment();
    if (wanted.has_value() && map_.has_value() && built_asset_ == wanted->asset &&
        builder_ != nullptr) {
        frame.map = &*map_;
        frame.brdf_lookup = builder_->brdf_lookup();
        frame.intensity = wanted->intensity;
        frame.yaw_degrees = wanted->yaw_degrees;
        frame.background = wanted->visible;
    }
    return frame;
}

std::optional<scene_renderer::AdaptiveExposure>
adaptive_exposure_for(const world::ExposureSettings& exposure) noexcept {
    if (!exposure.adaptive) {
        return std::nullopt;
    }
    return scene_renderer::AdaptiveExposure{.min_ev100 = exposure.min_ev100,
                                            .max_ev100 = exposure.max_ev100,
                                            .compensation = exposure.compensation,
                                            .brighten_speed = exposure.brighten_speed,
                                            .darken_speed = exposure.darken_speed};
}

std::optional<lighting::AtmosphereSettings>
atmosphere_settings_for(const scene_io::Scene& scene) noexcept {
    const std::optional<world::SkySettings>& sky = scene.sky();
    if (!sky.has_value()) {
        return std::nullopt;
    }
    return lighting::AtmosphereSettings{
        .aerosol_density = sky->aerosol_density,
        .ground_albedo = {sky->ground_albedo[0], sky->ground_albedo[1], sky->ground_albedo[2]}};
}

SceneAir scene_air(const scene_io::Scene& scene, std::optional<double> play_seconds) {
    if (!scene.weather().has_value()) {
        return {.clouds = scene.clouds(),
                .fog = scene.fog(),
                .wind = scene.wind(),
                .particles = scene.particles()};
    }
    const world::Weather& weather = *scene.weather();
    const world::WeatherConditions now = play_seconds.has_value()
                                             ? world::weather_at(weather, *play_seconds)
                                             : weather.states[weather.current].conditions;
    SceneAir air{.clouds = {}, .fog = {}, .wind = now.wind, .particles = now.particles};
    if (std::max({now.clouds.low_coverage, now.clouds.high_coverage, now.clouds.thin_coverage}) >
        0.0F) {
        air.clouds = now.clouds;
    }
    if (now.fog.density > 0.0F) {
        air.fog = now.fog;
    }
    return air;
}

std::optional<lighting::CloudSettings> cloud_settings_for(const SceneAir& air) noexcept {
    const std::optional<world::CloudSettings>& clouds = air.clouds;
    if (!clouds.has_value()) {
        return std::nullopt;
    }
    const std::array<float, 3>& wind = air.wind.velocity;
    return lighting::CloudSettings{.low = {.coverage = clouds->low_coverage,
                                           .kind = clouds->low_kind,
                                           .base_height = clouds->low_base_height,
                                           .thickness = clouds->low_thickness},
                                   .high = {.coverage = clouds->high_coverage,
                                            .kind = clouds->high_kind,
                                            .base_height = clouds->high_base_height,
                                            .thickness = clouds->high_thickness},
                                   .thin_coverage = clouds->thin_coverage,
                                   .density = clouds->density,
                                   .wind = {wind[0], wind[1], wind[2]}};
}

scene_renderer::ParticleInput particle_input_for(const SceneAir& air) noexcept {
    const std::array<float, 3>& wind = air.wind.velocity;
    const std::array<float, 3>& first = air.particles.leaf_color_first;
    const std::array<float, 3>& second = air.particles.leaf_color_second;
    return {.dust = air.particles.dust,
            .pollen = air.particles.pollen,
            .leaves = air.particles.leaves,
            .rain = air.particles.rain,
            .snow = air.particles.snow,
            .wind_velocity = {wind[0], wind[1], wind[2]},
            .wind_gustiness = air.wind.gustiness,
            .leaf_color_first = {first[0], first[1], first[2]},
            .leaf_color_second = {second[0], second[1], second[2]}};
}

std::optional<lighting::FogSettings> fog_settings_for(const SceneAir& air) noexcept {
    const std::optional<world::FogSettings>& fog = air.fog;
    if (!fog.has_value()) {
        return std::nullopt;
    }
    return lighting::FogSettings{
        .density = fog->density,
        .base_height = fog->base_height,
        .height_falloff = fog->height_falloff,
        .albedo = {fog->albedo[0], fog->albedo[1], fog->albedo[2]},
        .anisotropy = fog->anisotropy,
        .noise_strength = fog->noise_strength,
        .noise_scale = fog->noise_scale,
        .wind = {air.wind.velocity[0], air.wind.velocity[1], air.wind.velocity[2]},
        .volumetric_distance = fog->volumetric_distance};
}

} // namespace aurore::editor
