#include "fog_feature.hpp"

#include <aurore/core/light_units.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/gpu_layouts/fog.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <glm/gtc/matrix_access.hpp>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "mesh_pipelines.hpp"

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

constexpr std::uint32_t kInjectGroupEdge = 4;    // numthreads(4, 4, 4) of fog_inject
constexpr std::uint32_t kIntegrateGroupEdge = 8; // numthreads(8, 8, 1) of fog_integrate

// The volume takes the clouds a little before they are in its reach, so that it has been written,
// and the march starts at its end, when the camera gets there.
constexpr float kCloudMargin = 64.0F; // m

// What fills the volume around the clouds of a scene without fog.
constexpr lighting::FogSettings kNoFog{.density = 0.0F, .noise_strength = 0.0F};

void put_vec3(float (&destination)[3], const glm::vec3& value) noexcept {
    destination[0] = value.x;
    destination[1] = value.y;
    destination[2] = value.z;
}

} // namespace

FogFeature::FogFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled)
    : device_(device) {
    if (!enabled) {
        return;
    }
    const auto create = [&](std::string_view shader, std::uint32_t push_constant_size,
                            const shader_system::ShaderDefines& defines = {}) {
        rhi::ComputePipelineDesc desc{};
        desc.compute_shader = shaders.load(shader, defines);
        desc.push_constant_size = push_constant_size;
        return OwnedPipeline(device, device.create_compute_pipeline(desc));
    };
    for (std::size_t spots = 0; spots < inject_pipelines_.size(); ++spots) {
        inject_pipelines_.at(spots) =
            create("fog_inject.comp", sizeof(gpu_layouts::FogInjectPushConstants),
                   {{"SPOT_SHADOWS", spots == 0 ? "0" : "1"}});
    }
    integrate_pipeline_ =
        create("fog_integrate.comp", sizeof(gpu_layouts::FogIntegratePushConstants));
}

FogFeature::Volumes FogFeature::create(std::uint32_t width, std::uint32_t height,
                                       std::uint32_t slices) const {
    Volumes volumes{.width = width, .height = height, .slices = slices};
    // Created one by one, stopping at the first failure, so a refused size costs one device error.
    const auto create = [&](PersistentImage& volume, rhi::ResourceState rest) {
        volume = {
            .image = {device_, device_.create_sampled_image(
                                   {.width = width,
                                    .height = height,
                                    .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage,
                                    .depth = slices},
                                   {})},
            .rest = rest,
            .storage = true};
        return volume.handle().valid();
    };
    // Only compute passes read the injected volumes.
    const bool created = create(volumes.injected[0], rhi::ResourceState::ComputeShaderReadOnly) &&
                         create(volumes.injected[1], rhi::ResourceState::ComputeShaderReadOnly) &&
                         create(volumes.integrated, rhi::ResourceState::ShaderReadOnly);
    if (!created) {
        volumes.injected = {};
        volumes.integrated = {};
    }
    return volumes;
}

FogFeature::Volumes FogFeature::create_volumes(const FogQuality& quality,
                                               std::uint32_t render_width,
                                               std::uint32_t render_height) const {
    if (!volume().valid()) {
        return {};
    }
    Volumes created = create(group_count(render_width, quality.tile_size),
                             group_count(render_height, quality.tile_size), quality.slices);
    if (!created.integrated.handle().valid()) {
        throw std::runtime_error("the device cannot create the fog volumes");
    }
    return created;
}

void FogFeature::use_volumes(Volumes volumes) noexcept {
    volumes_ = std::move(volumes); // the device defers the old ones past the frames in flight
    creation_failed_ = false;
    history_key_.reset(); // the history belonged to the old volumes
}

bool FogFeature::ensure_volumes(std::uint32_t width, std::uint32_t height, std::uint32_t slices) {
    if (volumes_.width == width && volumes_.height == height && volumes_.slices == slices) {
        if (creation_failed_) {
            return false;
        }
        if (volume().valid()) {
            return true;
        }
    }
    use_volumes({}); // the old ones go before the new ones come
    use_volumes(create(width, height, slices));
    creation_failed_ = !volume().valid();
    if (creation_failed_) {
        AURORE_LOG_WARN("SceneRenderer",
                        "The fog volumes ({}x{}x{}) could not be created; the analytic fog applies "
                        "until the render size or the quality changes.",
                        width, height, slices);
    }
    return !creation_failed_;
}

lighting::FogParams FogFeature::prepare(FrameView& frame, const FrameInput& input,
                                        const lighting::CloudSettings* clouds) {
    const double now = std::isfinite(input.time_seconds) ? input.time_seconds : 0.0;
    const double before = std::exchange(drift_time_, now).value_or(0.0);
    const bool fog = input.fog != nullptr && lighting::fog_settings_error(*input.fog) == nullptr;
    const lighting::FogSettings* settings = fog ? input.fog : &kNoFog;
    const bool near_clouds =
        clouds != nullptr && lighting::clouds_within(*clouds, frame.camera.position.y,
                                                     settings->volumetric_distance + kCloudMargin);
    if (!(fog || near_clouds) || !inject_pipelines_[0].get().valid()) {
        // The volumes are kept for a later frame of the same size, but this one breaks the history.
        history_key_.reset();
        return {};
    }
    const FogQuality& quality = frame.quality.fog;
    lighting::FogParams params = lighting::make_fog_params(*settings);
    params.slice_count = quality.slices;
    const std::uint32_t width = group_count(frame.width, quality.tile_size);
    const std::uint32_t height = group_count(frame.height, quality.tile_size);
    FrameStats& stats = frame.stats;
    frame.fog_volumes = width > 0 && height > 0 && ensure_volumes(width, height, quality.slices);
    stats.fog_active = fog;
    frame.near_clouds = near_clouds && frame.fog_volumes;
    // A new volume is written by this frame's passes and named by the next frame; until then the
    // frame block names the black one.
    stats.fog_volume_bound = frame.fog_volumes && volumes_.integrated.written;

    // The temporal part (ADR-0034 section 5): this frame's jitter and noise drift, and whether the
    // previous fog frame's injected volume may be blended in.
    stats.fog_jitter = lighting::fog_frame_jitter(frame_index_);
    noise_drift_ = lighting::fog_noise_drift_after(noise_drift_, *settings, now - before);
    key_ = {
        .ev100 = history_ev100(input),
        .width = width,
        .height = height,
        .camera_position = frame.camera.position,
        .camera_forward = glm::normalize(frame.camera.target - frame.camera.position),
    };
    stats.fog_history_used =
        frame.fog_volumes && volumes_.injected[history_index_].written &&
        lighting::fog_history_usable(history_key_, key_, input.reset_fog_history);
    distance_ = params.volumetric_distance;
    if (stats.fog_history_used) {
        params.last_volumetric_distance = history_distance_;
    }
    return params;
}

void FogFeature::set_light(FrameView& frame, bool environment, bool new_light) noexcept {
    environment_ = environment;
    if (new_light || environment != history_environment_) {
        frame.stats.fog_history_used = false;
    }
}

void FogFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures, FrameView& frame) {
    injected_this_frame_ = false;
    if (!frame.fog_volumes) {
        return;
    }
    const rg::GraphImageHandle injected =
        volumes_.injected[history_index_ ^ 1U].import_into(graph, "injected fog");
    textures.fog_volume = volumes_.integrated.import_into(graph, "integrated fog");

    const bool point_lights = textures.cluster_ranges.valid();
    const bool spot_shadows = point_lights && reads_spot_shadows(frame);
    const bool clouds = frame.near_clouds && textures.cloud_map.valid();
    rg::PassDesc injection{
        .name = "Fog injection",
        .kind = rg::PassKind::Compute,
        .images = {{.image = textures.shadow_map, .usage = rg::Usage::ComputeRead},
                   {.image = injected, .usage = rg::Usage::ComputeWrite}},
        .execute = [this, &graph, &frame, point_lights, spot_shadows, clouds,
                    map = textures.cloud_map, shape = textures.cloud_shape,
                    detail = textures.cloud_detail](rhi::CommandList& cmd) {
            // The clouds are lit by the atmosphere's lookups.
            const bool lit = clouds && frame.sky_view_written;
            record_injection(cmd, frame,
                             {.point_lights = point_lights,
                              .spot_shadows = spot_shadows,
                              .clouds = lit,
                              .cloud_map = lit ? graph.image(map) : frame.black_image,
                              .cloud_shape = lit ? graph.image(shape) : frame.black_volume,
                              .cloud_detail = lit ? graph.image(detail) : frame.black_volume});
        }};
    if (clouds) {
        for (const rg::GraphImageHandle image : {textures.cloud_map, textures.cloud_shape,
                                                 textures.cloud_detail, textures.transmittance}) {
            injection.images.push_back({.image = image, .usage = rg::Usage::ComputeRead});
        }
    }
    if (spot_shadows) {
        injection.images.push_back(
            {.image = textures.spot_shadow_map, .usage = rg::Usage::ComputeRead});
    }
    if (textures.cloud_shadow.valid()) {
        injection.images.push_back(
            {.image = textures.cloud_shadow, .usage = rg::Usage::ComputeRead});
    }
    if (frame.stats.fog_history_used) {
        injection.images.push_back(
            {.image = volumes_.injected[history_index_].import_into(graph, "fog history"),
             .usage = rg::Usage::ComputeRead});
    }
    if (point_lights) {
        injection.buffers = {{.buffer = textures.cluster_ranges, .usage = rg::Usage::ComputeRead},
                             {.buffer = textures.light_indices, .usage = rg::Usage::ComputeRead}};
    }
    if (clouds && textures.clear_sky_diffuse.valid()) {
        injection.buffers.push_back(
            {.buffer = textures.clear_sky_diffuse, .usage = rg::Usage::ComputeRead});
    }
    if (textures.environment_diffuse.valid()) {
        injection.buffers.push_back(
            {.buffer = textures.environment_diffuse, .usage = rg::Usage::ComputeRead});
    }
    if (textures.exposure.valid()) {
        injection.buffers.push_back({.buffer = textures.exposure, .usage = rg::Usage::ComputeRead});
    }
    graph.add_pass(std::move(injection));
    graph.add_pass(
        {.name = "Fog integration",
         .kind = rg::PassKind::Compute,
         .images = {{.image = injected, .usage = rg::Usage::ComputeRead},
                    {.image = textures.fog_volume, .usage = rg::Usage::ComputeWrite}},
         .execute = [this, &frame](rhi::CommandList& cmd) { record_integration(cmd, frame); }});
}

void FogFeature::record_injection(rhi::CommandList& cmd, const FrameView& frame,
                                  const InjectionInputs& inputs) {
    const std::uint32_t target_index = history_index_ ^ 1U;
    const bool use_history = frame.stats.fog_history_used;
    const rhi::PipelineHandle pipeline = inject_pipelines_.at(inputs.spot_shadows ? 1 : 0).get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "frame", frame.frame_block);
        cmd.bind_group(
            pipeline, "pass",
            {{"history",
              rhi::SampledTextureView{.image = use_history
                                                   ? volumes_.injected[history_index_].handle()
                                                   : frame.black_volume}},
             {"destination",
              rhi::StorageTextureView{.image = volumes_.injected[target_index].handle()}},
             {"linear_clamp", rhi::StaticSampler::LinearClamp},
             {"clouds", frame.cloud_record},
             {"cloud_map", rhi::SampledTextureView{.image = inputs.cloud_map}},
             {"cloud_shape", rhi::SampledTextureView{.image = inputs.cloud_shape}},
             {"cloud_detail", rhi::SampledTextureView{.image = inputs.cloud_detail}},
             {"linear_repeat", rhi::StaticSampler::LinearRepeat}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Fog injection pass not recorded: {}", error.what());
        return;
    }

    // The rays that are exact at any height, only for the clouds: they move the rounding of a fog
    // near the ground, whose images must not change.
    const lighting::FogViewRays rays =
        frame.near_clouds ? lighting::fog_view_rays(frame.camera)
                          : lighting::fog_view_rays(glm::inverse(frame.camera.view_projection()),
                                                    frame.camera.position);
    gpu_layouts::FogInjectPushConstants push{};
    put_vec3(push.camera_position, rays.position);
    put_vec3(push.ray_centre, rays.centre);
    put_vec3(push.ray_right, rays.right);
    put_vec3(push.ray_up, rays.up);
    push.size = volumes_.width | (volumes_.height << 16U);
    push.jitter = frame.stats.fog_jitter;
    push.flags = (frame.shadows_active ? gpu_layouts::kFogInjectShadows : 0U) |
                 (use_history ? gpu_layouts::kFogInjectHistory : 0U) |
                 (inputs.point_lights ? gpu_layouts::kFogInjectPointLights : 0U) |
                 (inputs.clouds ? gpu_layouts::kFogInjectClouds : 0U);
    push.near_plane = frame.camera.near_plane;
    push.far_plane = frame.cluster_range; // the lit shader's cluster range (ADR-0036 section 4)
    const glm::vec3 noise_offset(noise_drift_);
    push.noise_offset_x = noise_offset.x;
    push.noise_offset_y = noise_offset.y;
    push.noise_offset_z = noise_offset.z;
    if (use_history) {
        const glm::mat3 to_previous = lighting::fog_reprojection_matrix(history_rays_);
        put_vec3(push.previous_position, history_rays_.position);
        put_vec3(push.to_previous_row0, glm::row(to_previous, 0));
        put_vec3(push.to_previous_row1, glm::row(to_previous, 1));
        put_vec3(push.to_previous_row2, glm::row(to_previous, 2));
    }
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(group_count(volumes_.width, kInjectGroupEdge),
                 group_count(volumes_.height, kInjectGroupEdge),
                 group_count(volumes_.slices, kInjectGroupEdge));
    // This frame is the next one's history.
    volumes_.injected[target_index].written = true;
    history_index_ = target_index;
    history_key_ = key_;
    history_rays_ = rays;
    history_distance_ = distance_;
    history_environment_ = environment_;
    ++frame_index_;
    injected_this_frame_ = true;
}

void FogFeature::record_integration(rhi::CommandList& cmd, FrameView& frame) {
    if (!injected_this_frame_) {
        return;
    }
    const rhi::PipelineHandle pipeline = integrate_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        // The injection made its volume the history.
        cmd.bind_group(
            pipeline, "pass",
            {{"fog", frame.fog_record},
             {"injected",
              rhi::SampledTextureView{.image = volumes_.injected[history_index_].handle()}},
             {"destination", rhi::StorageTextureView{.image = volumes_.integrated.handle()}},
             {"linear_clamp", rhi::StaticSampler::LinearClamp}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Fog integration pass not recorded: {}", error.what());
        return;
    }
    const gpu_layouts::FogIntegratePushConstants push{.width = volumes_.width,
                                                      .height = volumes_.height};
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(group_count(volumes_.width, kIntegrateGroupEdge),
                 group_count(volumes_.height, kIntegrateGroupEdge), 1);
    volumes_.integrated.written = true;
    frame.stats.fog_volume_recorded = true;
}

} // namespace aurore::scene_renderer
