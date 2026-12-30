#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/gpu_layouts/frame.hpp>
#include <aurore/gpu_layouts/lighting.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/lighting/light_culling.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <exception>
#include <format>
#include <optional>
#include <stdexcept>
#include <utility>

#include "features/atmosphere_feature.hpp"
#include "features/cloud_feature.hpp"
#include "features/cover_feature.hpp"
#include "features/exposure_feature.hpp"
#include "features/fog_feature.hpp"
#include "features/frame_view.hpp"
#include "features/grass_feature.hpp"
#include "features/light_culling_feature.hpp"
#include "features/mesh_pipelines.hpp"
#include "features/particle_feature.hpp"
#include "features/post_feature.hpp"
#include "features/scene_opaque_feature.hpp"
#include "features/shadow_feature.hpp"
#include "features/skinning_feature.hpp"
#include "features/sky_environment_feature.hpp"
#include "features/spot_shadow_feature.hpp"
#include "features/terrain_feature.hpp"
#include "features/vegetation_feature.hpp"

namespace aurore::scene_renderer {

std::filesystem::path default_shader_directory() {
    return core::path_from_utf8(AURORE_SCENE_RENDERER_SHADERS_DIR);
}

SceneRenderer::SceneRenderer(rhi::Device& device, const SceneRendererDesc& desc)
    : device_(device), frame_(std::make_unique<FrameView>()) {
    try {
        create_resources(desc);
    } catch (...) {
        destroy_resources();
        throw;
    }
}

SceneRenderer::~SceneRenderer() {
    destroy_resources();
}

void SceneRenderer::create_resources(const SceneRendererDesc& desc) {
    const std::filesystem::path directory =
        desc.shader_directory.empty() ? default_shader_directory() : desc.shader_directory;

    shader_system::ShaderLibrary shaders(directory, device_.capabilities().shader_format);

    entity_id_output_ = desc.entity_id_output;

    skinning_feature_ = std::make_unique<SkinningFeature>(device_, shaders);
    shadow_feature_ = std::make_unique<ShadowFeature>(device_, shaders, desc.shadows);
    spot_shadow_feature_ = std::make_unique<SpotShadowFeature>(device_, desc.shadows);
    light_culling_feature_ =
        std::make_unique<LightCullingFeature>(device_, shaders, desc.light_culling);
    atmosphere_feature_ = std::make_unique<AtmosphereFeature>(device_, shaders, desc.atmosphere);
    sky_environment_feature_ =
        std::make_unique<SkyEnvironmentFeature>(device_, shaders, desc.atmosphere);
    fog_feature_ = std::make_unique<FogFeature>(device_, shaders, desc.atmosphere);
    cloud_feature_ = std::make_unique<CloudFeature>(device_, shaders, desc.atmosphere);
    terrain_feature_ = std::make_unique<TerrainFeature>(device_, shaders, desc.entity_id_output);
    // Only the scene's renderer, the one that culls lights, draws vegetation.
    vegetation_feature_ = std::make_unique<VegetationFeature>(device_, shaders, desc.light_culling,
                                                              desc.entity_id_output);
    grass_feature_ =
        std::make_unique<GrassFeature>(device_, shaders, desc.light_culling, desc.entity_id_output);
    scene_feature_ = std::make_unique<SceneOpaqueFeature>(device_, shaders, desc.entity_id_output,
                                                          desc.environment_background);
    particle_feature_ = std::make_unique<ParticleFeature>(device_, shaders, desc.atmosphere);
    cover_feature_ =
        std::make_unique<CoverFeature>(device_, shaders, desc.atmosphere, desc.color_format);
    exposure_feature_ = std::make_unique<ExposureFeature>(device_, shaders, desc.atmosphere);
    post_feature_ = std::make_unique<PostFeature>(device_, shaders, desc.color_format);

    create_instance_buffers(desc.instance_capacity == 0 ? 1U : desc.instance_capacity);
    create_frame_resources();
}

void SceneRenderer::create_frame_resources() {
    // Each record starts at an offset the device can bind.
    const std::size_t alignment =
        std::max<std::size_t>(device_.capabilities().storage_buffer_offset_alignment, 1);
    const auto place = [this, alignment](std::size_t size) {
        const std::size_t offset = record_offsets_.stride;
        record_offsets_.stride = (offset + size + alignment - 1) / alignment * alignment;
        return offset;
    };
    record_offsets_ = {};
    record_offsets_.cascades = place(sizeof(ShadowFeature::Cascades));
    record_offsets_.spot_shadows = place(sizeof(SpotShadowFeature::Records));
    record_offsets_.environment = place(sizeof(lighting::EnvironmentParams));
    record_offsets_.atmosphere = place(sizeof(lighting::AtmosphereParams));
    record_offsets_.fog = place(sizeof(lighting::FogParams));
    record_offsets_.clouds = place(sizeof(lighting::CloudParams));
    record_offsets_.cloud_shadow = place(sizeof(lighting::CloudShadowParams));
    record_offsets_.terrain = place(sizeof(TerrainParams));
    record_offsets_.vegetation = place(sizeof(VegetationParams));
    record_offsets_.particles = place(sizeof(ParticleParams));
    record_offsets_.cover = place(sizeof(CoverParams));
    record_offsets_.exposure = place(sizeof(ExposureState));
    record_offsets_.exposure_params = place(sizeof(ExposureParams));
    record_offsets_.lights = place(lighting::kMaxLights * sizeof(lighting::LightData));
    record_offsets_.materials =
        place(gpu_layouts::kMaxMaterials * sizeof(gpu_layouts::MaterialParams));
    record_offsets_.leaves = place(sizeof(LeafParams));
    record_offsets_.leaf_crowns = place(gpu_layouts::kMaxLeafCrowns * sizeof(LeafCrown));
    frame_record_bytes_.assign(record_offsets_.stride, std::byte{0});
    frame_records_ =
        device_.create_buffer({.size = record_offsets_.stride * device_.frames_in_flight(),
                               .usage = rhi::BufferUsage::StorageBuffer,
                               .memory = rhi::MemoryUsage::CpuToGpu});

    const auto create_black = [this](const rhi::SampledImageDesc& image) {
        const std::vector<std::byte> zeros(rhi::sampled_image_data_bytes(image));
        const rhi::ImageHandle created = device_.create_sampled_image(image, zeros);
        if (!created.valid()) {
            throw std::runtime_error("scene_renderer: the device cannot create the black images");
        }
        return created;
    };
    black_image_ = create_black({.width = 1, .height = 1});
    black_cube_ =
        create_black({.width = 1, .height = 1, .array_layers = rhi::kCubeFaceCount, .cube = true});
    black_volume_ = create_black({.width = 1, .height = 1, .depth = 2}); // the smallest 3D image
    frame_->black_volume = black_volume_;
    frame_->black_image = black_image_;
}

void SceneRenderer::create_instance_buffers(std::uint32_t capacity) {
    std::vector<rhi::BufferHandle> created(device_.frames_in_flight());
    if (created.empty()) {
        throw std::logic_error("scene_renderer: device reported zero frames in flight");
    }
    try {
        for (auto& buffer : created) {
            rhi::BufferDesc buffer_desc{};
            buffer_desc.size = static_cast<std::size_t>(capacity) * sizeof(InstanceData);
            buffer_desc.usage = rhi::BufferUsage::VertexBuffer;
            buffer_desc.memory = rhi::MemoryUsage::CpuToGpu;
            buffer = device_.create_buffer(buffer_desc);
        }
    } catch (...) {
        for (const auto& buffer : created) {
            if (buffer.valid()) {
                device_.destroy_buffer(buffer);
            }
        }
        throw;
    }
    // Only now retire the old buffers (the device defers the destruction past in-flight frames).
    for (auto& buffer : instance_buffers_) {
        if (buffer.valid()) {
            device_.destroy_buffer(buffer);
        }
    }
    instance_buffers_.swap(created);
    instance_capacity_ = capacity;
    frame_->stats.instance_capacity = capacity;
}

void SceneRenderer::destroy_resources() noexcept {
    // Device::destroy_* defer past in-flight frames; invalid handles are skipped.
    for (rhi::BufferHandle* buffer : {&frame_records_}) {
        if (buffer->valid()) {
            device_.destroy_buffer(*buffer);
            *buffer = {};
        }
    }
    for (rhi::ImageHandle* image : {&black_image_, &black_cube_, &black_volume_}) {
        if (image->valid()) {
            device_.destroy_image(*image);
            *image = {};
        }
    }
    for (auto& buffer : instance_buffers_) {
        if (buffer.valid()) {
            device_.destroy_buffer(buffer);
            buffer = {};
        }
    }
}

std::optional<std::string> SceneRenderer::set_quality(const QualityProfile& quality) {
    const bool shadows = quality.shadows != frame_->quality.shadows;
    const bool fog = quality.fog != frame_->quality.fog;
    const bool sky = quality.sky != frame_->quality.sky;
    const auto sized_bytes = [&](const QualityProfile& profile) {
        return (shadows ? shadow_map_bytes(profile.shadows) : 0) +
               (shadows && spot_shadow_feature_->has_maps() ? spot_shadow_map_bytes(profile.shadows)
                                                            : 0) +
               (fog && fog_feature_->volume().valid()
                    ? fog_volume_bytes(profile.fog, frame_->width, frame_->height)
                    : 0);
    };
    // The old resources live until the frames in flight end, so the new ones come on top. A switch
    // that ends up freeing memory is never refused here.
    const std::uint64_t bytes = sized_bytes(quality);
    const rhi::MemoryBudget budget = device_.memory_budget();
    if (bytes > sized_bytes(frame_->quality) && budget.budget_bytes > 0 &&
        budget.usage_bytes + bytes > budget.budget_bytes) {
        return std::format("it needs {} MiB of device memory, and {} of {} MiB are in use",
                           bytes >> 20U, budget.usage_bytes >> 20U, budget.budget_bytes >> 20U);
    }
    try {
        std::optional<PersistentImage> shadow_map;
        std::optional<FogFeature::Volumes> fog_volumes;
        std::optional<PersistentImage> sky_view;
        if (shadows) {
            shadow_map = shadow_feature_->create_map(quality.shadows);
        }
        if (fog) {
            fog_volumes = fog_feature_->create_volumes(quality.fog, frame_->width, frame_->height);
        }
        if (sky) {
            sky_view = atmosphere_feature_->create_sky_view(quality.sky);
        }
        // Nothing below fails.
        if (shadow_map.has_value()) {
            shadow_feature_->use_map(std::move(*shadow_map));
        }
        if (fog_volumes.has_value()) {
            fog_feature_->use_volumes(std::move(*fog_volumes));
        }
        if (sky_view.has_value()) {
            atmosphere_feature_->use_sky_view(std::move(*sky_view));
            // The sky's environment stays until it is rebuilt from the new sky view.
            sky_environment_feature_->rebuild();
        }
    } catch (const std::exception& error) {
        return error.what();
    }
    frame_->quality = quality;
    return std::nullopt;
}

const QualityProfile& SceneRenderer::quality() const noexcept {
    return frame_->quality;
}

void SceneRenderer::begin_frame(const FrameInput& input) {
    frame_->camera = input.camera;
    frame_->width = input.render_width;
    frame_->height = input.render_height;
    frame_->heatmap = input.debug_heatmap;
    frame_->debug_cover = input.debug_cover;
    frame_->preview = !input.upload_lights && !input.upload_environment;

    frame_->lights = prepare_lights(input.lights);
    frame_->cluster_range = cluster_range(frame_->camera, frame_->lights.lights);
    frame_->background_fog_distance =
        background_fog_distance(frame_->camera, input.background_fog_distance);

    // A preview frame has no sky. With one, the sun light reaching the scene is attenuated by the
    // atmosphere (ADR-0033 section 5), and the record carries the frame's sun and camera.
    std::optional<lighting::AtmosphereParams> sky;
    frame_->stats.sun_transmittance = core::Vec3{0.0F};
    if (input.upload_environment &&
        atmosphere_feature_->usable(input.atmosphere, frame_->quality.sky)) {
        sky = lighting::make_atmosphere_params(*input.atmosphere);
        frame_->stats.sun_transmittance =
            couple_sun_to_atmosphere(frame_->lights, *sky, frame_->camera.position, input.night);
    }
    frame_->stats.moon_is_key =
        sky.has_value() && (sky->flags & lighting::kAtmosphereFlagMoonIsKey) != 0;
    if (sky.has_value() && !sky_last_frame_ && sky_environment_feature_->outdated(*sky)) {
        // A sky that returns (or a new scene's) with another sun or medium: the kept environment
        // and the last sky view belong to the old one, so this frame has no light of the sky
        // and the next one builds from this frame's sky view.
        sky_environment_feature_->forget();
        atmosphere_feature_->forget_sky_view();
    }
    if (input.upload_environment) {
        sky_last_frame_ = sky.has_value();
    }

    frame_->clock = input.night != nullptr;
    frame_->shadows_enabled = input.upload_lights && input.shadows_enabled;
    frame_->shadow_distance = input.shadow_distance;
    frame_->shadows_active = shadow_feature_->prepare(*frame_);
    frame_->cascades = {};
    if (frame_->shadows_active) {
        frame_->cascades =
            std::span(shadow_feature_->cascades()).first(frame_->quality.shadows.cascades);
    }

    spot_shadow_feature_->prepare(*frame_, input);

    atmosphere_record_ = atmosphere_feature_->prepare(*frame_, sky);

    frame_->stats.fog_active = false;
    frame_->stats.fog_volume_bound = false;
    frame_->stats.fog_volume_recorded = false;
    frame_->stats.fog_history_used = false;
    frame_->stats.fog_jitter = 0.0F;
    fog_record_ = {};
    frame_->fog_volumes = false;
    frame_->near_clouds = false;
    frame_->near_clouds_end = 0.0F;
    if (input.upload_environment) {
        fog_record_ = fog_feature_->prepare(*frame_, input, cloud_feature_->drawn(*frame_, input));
    }
    frame_->stats.clouds_active = false;
    frame_->stats.clouds_recorded = false;
    frame_->stats.cloud_history_used = false;
    cloud_record_ = {};
    cloud_shadow_record_ = {};
    frame_->cloud_shadows = false;
    if (input.upload_environment) {
        cloud_record_ = cloud_feature_->prepare(*frame_, input, fog_record_.volumetric_distance);
        cloud_shadow_record_ = cloud_feature_->prepare_shadow(*frame_, input, atmosphere_record_);
    }

    environment_record_ = {};
    frame_->stats.sky_environment_rebuilt = false;
    if (sky.has_value()) {
        // With a sky the sky's environment lights the frame in place of the image one (ADR-0033
        // section 4).
        environment_record_ = sky_environment_feature_->prepare(
            *frame_, atmosphere_feature_->sky_view_params(), cloud_feature_->sky_clouds(*frame_),
            input.reset_fog_history);
        if (!environment_record_.active && sky_environment_feature_->waits_for_sky_view()) {
            // The first frame of a sky, which the next one builds from: no light of the sky, rather
            // than the constant ambient term, which is far too bright for a night (KI-0034).
            environment_record_.params.flags = lighting::kEnvironmentFlagHasEnvironment;
        }
    } else {
        sky_environment_feature_->skip();
        if (input.upload_environment) {
            environment_record_ = prepare_environment(input.environment);
        }
    }
    sky_diffuse_ = sky.has_value() && environment_record_.active;
    const bool new_light = sky.has_value() && sky_environment_feature_->new_light();
    fog_feature_->set_light(*frame_, environment_record_.active, new_light);
    if (new_light) {
        CloudFeature::drop_history(*frame_);
    }
    exposure_feature_->prepare(*frame_, input, sky, new_light);
    if (input.upload_environment) {
        // With a sky the sky is the background (ADR-0033 section 1), never the environment's.
        frame_->sky_background = sky.has_value() && input.sky_background;
        const bool wanted = sky.has_value()
                                ? frame_->sky_background
                                : environment_record_.active && environment_record_.background;
        frame_->background_active =
            wanted && scene_feature_->has_background() && !input.debug_heatmap;
        frame_->sky_background = frame_->sky_background && frame_->background_active;
    } else {
        frame_->background_active = false;
        frame_->sky_background = false;
    }
    frame_->stats.sky_environment_active = sky_diffuse_;
    frame_->stats.environment_active = environment_record_.active;
    frame_->stats.background_active = frame_->background_active;

    materials_.assign(input.materials.begin(), input.materials.end());
    if (materials_.size() > gpu_layouts::kMaxMaterials) {
        throw std::invalid_argument("scene_renderer: more than kMaxMaterials materials");
    }
    frame_->plan = plan_draws(skinning_feature_->prepare(frame_->stats, input));
    spot_shadow_feature_->keep_drawn_maps(*frame_, input);
    frame_->culling =
        cull_draws(frame_->plan.draws, frame_->camera, frame_->cascades, frame_->spot_views);
    cover_feature_->prepare(*frame_, input);
    terrain_record_ = terrain_feature_->prepare(*frame_, input.terrain);
    vegetation_feature_->prepare(*frame_, input);
    grass_feature_->prepare(*frame_, input);
    particle_record_ = particle_feature_->prepare(*frame_, input);
    particle_feature_->leaves().prepare(*frame_, input);

    frame_->stats.draws_submitted = frame_->culling.drawn;
    frame_->stats.draws_culled = frame_->culling.culled;
    frame_->stats.shadow_draws_submitted = frame_->culling.shadow_drawn;
    frame_->stats.shadow_draws_culled = frame_->culling.shadow_culled;
    frame_->stats.draws_skipped = frame_->plan.skipped;
    frame_->stats.has_sun = frame_->lights.has_sun;
    frame_->stats.ignored_directional = frame_->lights.ignored_directional;
    frame_->stats.ignored_punctual = frame_->lights.ignored_punctual;
    frame_->stats.clusters_overflow =
        light_culling_feature_->enabled() &&
        lighting::clusters_overflow(frame_->lights.lights, cluster_view(*frame_));
    frame_->stats.shadows_active = frame_->shadows_active;
    frame_uploaded_ = false;
}

void SceneRenderer::ensure_frame_uploaded() {
    if (frame_uploaded_) {
        return;
    }
    if (frame_->plan.instances.size() > instance_capacity_) {
        std::uint32_t capacity = instance_capacity_;
        while (capacity < frame_->plan.instances.size()) {
            capacity *= 2;
        }
        create_instance_buffers(capacity);
    }
    const std::size_t slot =
        static_cast<std::size_t>(uploaded_frames_++ % instance_buffers_.size());
    frame_->instances = instance_buffers_[slot];
    if (!frame_->plan.instances.empty()) {
        device_.upload_buffer_data(frame_->instances, 0, frame_->plan.instances.data(),
                                   frame_->plan.instances.size() * sizeof(InstanceData));
    }
    upload_frame_records(slot);
    frame_uploaded_ = true;
}

void SceneRenderer::upload_frame_records(std::size_t slot) {
    const std::size_t base = slot * record_offsets_.stride;
    // The records up to the lights in use go up together; then the materials in use.
    const auto put = [this](std::size_t offset, const void* data, std::size_t size) {
        std::memcpy(frame_record_bytes_.data() + offset, data, size);
    };
    put(record_offsets_.cascades, shadow_feature_->cascades().data(),
        sizeof(ShadowFeature::Cascades));
    put(record_offsets_.spot_shadows, spot_shadow_feature_->records().data(),
        sizeof(SpotShadowFeature::Records));
    put(record_offsets_.environment, &environment_record_.params,
        sizeof(environment_record_.params));
    put(record_offsets_.atmosphere, &atmosphere_record_, sizeof(atmosphere_record_));
    put(record_offsets_.fog, &fog_record_, sizeof(fog_record_));
    put(record_offsets_.clouds, &cloud_record_, sizeof(cloud_record_));
    put(record_offsets_.cloud_shadow, &cloud_shadow_record_, sizeof(cloud_shadow_record_));
    put(record_offsets_.terrain, &terrain_record_, sizeof(terrain_record_));
    put(record_offsets_.vegetation, &frame_->vegetation, sizeof(frame_->vegetation));
    put(record_offsets_.exposure, &exposure_feature_->authored(), sizeof(ExposureState));
    put(record_offsets_.exposure_params, &exposure_feature_->params(), sizeof(ExposureParams));
    put(record_offsets_.particles, &particle_record_, sizeof(particle_record_));
    CoverMap cover_map = cover_feature_->map();
    CoverParams& cover = cover_map.params;
    const bool cover_readable = cover_feature_->readable(*frame_, frame_->view);
    if (!cover_readable) {
        cover.flags = 0;
    }
    put(record_offsets_.cover, &cover, sizeof(cover));
    const std::size_t light_bytes = std::span(frame_->lights.lights).size_bytes();
    put(record_offsets_.lights, frame_->lights.lights.data(), light_bytes);
    device_.upload_buffer_data(frame_records_, base, frame_record_bytes_.data(),
                               record_offsets_.lights + light_bytes);
    if (!materials_.empty()) {
        device_.upload_buffer_data(frame_records_, base + record_offsets_.materials,
                                   materials_.data(), std::span(materials_).size_bytes());
    }
    if (const LeafParams* const leaves = particle_feature_->leaves().record()) {
        device_.upload_buffer_data(frame_records_, base + record_offsets_.leaves, leaves,
                                   sizeof(*leaves));
        const std::span<const LeafCrown> crowns = particle_feature_->leaves().crowns();
        if (!crowns.empty()) {
            device_.upload_buffer_data(frame_records_, base + record_offsets_.leaf_crowns,
                                       crowns.data(), crowns.size_bytes());
        }
    }

    const auto record = [this, base](std::size_t offset, std::size_t size) {
        return rhi::BufferRange{.buffer = frame_records_, .offset = base + offset, .size = size};
    };
    const auto image_or = [](bool present, rhi::ImageHandle image, rhi::ImageHandle black,
                             std::uint32_t mip_count = 1) {
        return present ? rhi::SampledTextureView{.image = image, .mip_count = mip_count}
                       : rhi::SampledTextureView{.image = black};
    };
    const EnvironmentRecord& environment = environment_record_;
    const bool sky = frame_->stats.atmosphere_active;
    frame_->light_records =
        record(record_offsets_.lights, lighting::kMaxLights * sizeof(lighting::LightData));
    frame_->atmosphere_record =
        record(record_offsets_.atmosphere, sizeof(lighting::AtmosphereParams));
    frame_->fog_record = record(record_offsets_.fog, sizeof(lighting::FogParams));
    frame_->cloud_record = record(record_offsets_.clouds, sizeof(lighting::CloudParams));
    frame_->cloud_shadow_record =
        record(record_offsets_.cloud_shadow, sizeof(lighting::CloudShadowParams));
    frame_->vegetation_record = record(record_offsets_.vegetation, sizeof(VegetationParams));
    frame_->particle_record = record(record_offsets_.particles, sizeof(ParticleParams));
    frame_->cover_record = record(record_offsets_.cover, sizeof(CoverParams));
    frame_->authored_exposure = record(record_offsets_.exposure, sizeof(ExposureState));
    frame_->exposure_params = record(record_offsets_.exposure_params, sizeof(ExposureParams));
    frame_->exposure = exposure_feature_->current().valid()
                           ? rhi::BufferRange{.buffer = exposure_feature_->current()}
                           : frame_->authored_exposure;
    frame_->leaf_record = record(record_offsets_.leaves, sizeof(LeafParams));
    frame_->leaf_crowns =
        record(record_offsets_.leaf_crowns, gpu_layouts::kMaxLeafCrowns * sizeof(LeafCrown));
    frame_block_ = {
        {"lights", frame_->light_records},
        {"cluster_ranges", rhi::BufferRange{.buffer = light_culling_feature_->cluster_ranges()}},
        {"light_indices", rhi::BufferRange{.buffer = light_culling_feature_->light_indices()}},
        {"shadow_cascades", record(record_offsets_.cascades, sizeof(ShadowFeature::Cascades))},
        {"shadow_map", rhi::SampledTextureView{.image = shadow_feature_->shadow_map()}},
        {"shadow_sampler", rhi::StaticSampler::ShadowCompare},
        {"spot_shadows", record(record_offsets_.spot_shadows, sizeof(SpotShadowFeature::Records))},
        {"spot_shadow_map", rhi::SampledTextureView{.image = spot_shadow_feature_->shadow_map()}},
        {"exposure", frame_->exposure},
        {"environment", record(record_offsets_.environment, sizeof(lighting::EnvironmentParams))},
        {"environment_diffuse",
         sky_diffuse_ ? rhi::BufferRange{.buffer = sky_environment_feature_->diffuse()}
                      : record(record_offsets_.environment, lighting::kEnvironmentDiffuseShSize)},
        {"clear_sky_diffuse",
         sky_diffuse_ ? rhi::BufferRange{.buffer = sky_environment_feature_->clear_diffuse()}
                      : record(record_offsets_.environment, lighting::kEnvironmentDiffuseShSize)},
        {"environment_specular",
         image_or(environment.active, environment.cube, black_cube_, environment.mip_count)},
        {"environment_brdf", image_or(environment.active, environment.brdf_lookup, black_image_)},
        {"atmosphere", frame_->atmosphere_record},
        {"atmosphere_transmittance",
         image_or(sky, atmosphere_feature_->transmittance(), black_image_)},
        {"atmosphere_multi_scattering",
         image_or(sky, atmosphere_feature_->multi_scattering(), black_image_)},
        {"atmosphere_sky_view", image_or(sky, atmosphere_feature_->sky_view(), black_image_)},
        {"atmosphere_aerial_perspective",
         image_or(frame_->stats.aerial_perspective_active,
                  atmosphere_feature_->aerial_perspective(), black_volume_)},
        {"fog", frame_->fog_record},
        {"fog_volume",
         image_or(frame_->stats.fog_volume_bound, fog_feature_->volume(), black_volume_)},
        {"cloud_shadow", frame_->cloud_shadow_record},
        {"cloud_shadow_map",
         image_or(frame_->cloud_shadows, cloud_feature_->shadow_map(), black_image_)},
        {"cover", frame_->cover_record},
        {"cover_map", image_or(cover_readable, cover_map.image, black_image_)},
        {"linear_clamp", rhi::StaticSampler::LinearClamp}};
    scene_block_ = {
        {"materials", record(record_offsets_.materials,
                             gpu_layouts::kMaxMaterials * sizeof(gpu_layouts::MaterialParams))},
        {"terrain", record(record_offsets_.terrain, sizeof(TerrainParams))},
        {"vegetation", frame_->vegetation_record}};
    frame_->frame_block = frame_block_;
    frame_->scene_block = scene_block_;
}

CoverMap SceneRenderer::cover_map() const noexcept {
    return cover_feature_->map();
}

const FrameStats& SceneRenderer::frame_stats() const noexcept {
    return frame_->stats;
}

std::span<const std::uint64_t> SceneRenderer::spots_without_shadow() const noexcept {
    return spot_shadow_feature_->without_shadow();
}

std::span<const rhi::BindGroupResource> SceneRenderer::frame_block() {
    ensure_frame_uploaded();
    return frame_block_;
}

std::span<const rhi::BindGroupResource> SceneRenderer::scene_block() {
    ensure_frame_uploaded();
    return scene_block_;
}

void SceneRenderer::add_passes(render_graph::RenderGraph& graph, const ViewDesc& view) {
    if (entity_id_output_ && !view.entity_id.valid()) {
        throw std::invalid_argument("SceneRenderer::add_passes: the renderer writes entity ids, "
                                    "but the view has no id target");
    }
    if ((view.output_width != 0 && view.output_width != frame_->width) ||
        (view.output_height != 0 && view.output_height != frame_->height)) {
        throw std::invalid_argument("SceneRenderer::add_passes: the output size must be the render "
                                    "size, there is no upscaling pass");
    }
    frame_->view = view;
    ensure_frame_uploaded();
    frame_->sky_view_written = false;

    FrameTextures textures;
    exposure_feature_->import_current(graph, textures);
    // First of all, and in every view: whatever draws the meshes reads what it writes.
    skinning_feature_->add_passes(graph, textures);
    // Also without the other prepasses: the frame block already names what they write.
    sky_environment_feature_->add_passes(graph, textures, *frame_, *atmosphere_feature_,
                                         *cloud_feature_);
    if (view.prepasses) {
        // Before the cascades, which draw the culled shadow casters.
        vegetation_feature_->add_passes(graph, textures, *frame_);
        grass_feature_->add_passes(graph, textures, *frame_);
        atmosphere_feature_->add_passes(graph, textures, *frame_);
        shadow_feature_->add_passes(graph, textures, *frame_,
                                    [this](rhi::CommandList& cmd, std::uint32_t cascade) {
                                        vegetation_feature_->draw_shadow(cmd, *frame_, cascade);
                                        grass_feature_->draw_shadow(cmd, *frame_, cascade);
                                        terrain_feature_->draw_shadow(cmd, *frame_, cascade);
                                    });
        spot_shadow_feature_->add_passes(graph, textures, *frame_,
                                         [this](rhi::CommandList& cmd, std::uint32_t spot) {
                                             shadow_feature_->draw_meshes(cmd, *frame_, spot);
                                             terrain_feature_->draw_shadow(cmd, *frame_, spot);
                                             vegetation_feature_->draw_shadow(cmd, *frame_, spot);
                                         });
        cover_feature_->add_passes(
            graph, textures, *frame_,
            [this](rhi::CommandList& cmd) {
                shadow_feature_->draw_meshes(cmd, *frame_, kAboveView);
                terrain_feature_->draw_shadow(cmd, *frame_, kAboveView);
            },
            [this](rhi::CommandList& cmd) {
                vegetation_feature_->draw_shadow(cmd, *frame_, kAboveView);
            });
        if (!frame_->heatmap) {
            particle_feature_->leaves().add_simulation(graph, textures, *frame_);
        }
        light_culling_feature_->add_passes(graph, textures, *frame_);
        cloud_feature_->add_image_passes(graph, textures, *frame_);
        fog_feature_->add_passes(graph, textures, *frame_);
    }
    if (frame_->width == 0 || frame_->height == 0) {
        return;
    }
    scene_feature_->add_passes(graph, textures, *frame_, [this](rhi::CommandList& cmd) {
        // The terrain first: a large occluder in front of most meshes; then the plants on it.
        terrain_feature_->draw(cmd, *frame_);
        vegetation_feature_->draw(cmd, *frame_);
        grass_feature_->draw(cmd, *frame_);
    });
    particle_feature_->leaves().add_drawing(graph, textures, *frame_);
    // Without the prepasses there is no sky to light them.
    if (view.prepasses && !frame_->heatmap) {
        cloud_feature_->add_passes(graph, textures, *frame_);
        particle_feature_->add_passes(graph, textures, *frame_);
    }
    if (!frame_->debug_cover || !cover_feature_->add_view(graph, textures, *frame_)) {
        exposure_feature_->add_passes(graph, textures, *frame_);
        post_feature_->add_passes(graph, textures, *frame_);
    }
}

} // namespace aurore::scene_renderer
