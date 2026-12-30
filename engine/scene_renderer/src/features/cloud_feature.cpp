#include "cloud_feature.hpp"

#include <aurore/core/light_units.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/lighting/fog.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/matrix.hpp>
#include <string_view>
#include <utility>

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

constexpr std::uint32_t kNoiseGroupEdge = 4; // numthreads(4, 4, 4) of cloud_noise
constexpr std::uint32_t kGroupEdge = 8;      // numthreads(8, 8, 1) of the others
constexpr float kOtherStart = 0.1F; // a march that starts farther off, as a part of the way

// The most steps of a shadow ray through a layer. A low sun looks through 16 km of one. Then the
// short count steps over whole clouds, which does not show while the sun stands still. Under a
// clock their shadows would come and go in each frame.
constexpr float kShadowSteps = 20.0F;
constexpr float kShadowStepsWithClock = 64.0F;

void put_vec3(float (&destination)[3], const glm::vec3& value) noexcept {
    destination[0] = value.x;
    destination[1] = value.y;
    destination[2] = value.z;
}

} // namespace

bool SkyClouds::same_but_for_movement(const SkyClouds& other) const noexcept {
    const lighting::CloudParams& a = params;
    const lighting::CloudParams& b = other.params;
    return std::ranges::equal(a.base_height, b.base_height) &&
           std::ranges::equal(a.inverse_thickness, b.inverse_thickness) &&
           std::ranges::equal(a.kind, b.kind) && std::ranges::equal(a.coverage, b.coverage) &&
           a.density == b.density && a.thin_coverage == b.thin_coverage &&
           map_coverage == other.map_coverage;
}

bool SkyClouds::same_place(const SkyClouds& other) const noexcept {
    return std::ranges::equal(params.drift, other.params.drift) &&
           camera_position == other.camera_position;
}

CloudFeature::CloudFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled)
    : device_(device) {
    if (!enabled) {
        return;
    }
    const auto create = [&](std::string_view shader, std::uint32_t push_constant_size) {
        rhi::ComputePipelineDesc desc{};
        desc.compute_shader = shaders.load(shader);
        desc.push_constant_size = push_constant_size;
        return OwnedPipeline(device, device.create_compute_pipeline(desc));
    };
    noise_pipeline_ = create("cloud_noise.comp", sizeof(gpu_layouts::CloudNoisePushConstants));
    map_pipeline_ = create("cloud_map.comp", sizeof(gpu_layouts::CloudMapPushConstants));
    thin_map_pipeline_ =
        create("cloud_thin_map.comp", sizeof(gpu_layouts::CloudThinMapPushConstants));
    march_pipeline_ = create("cloud_march.comp", sizeof(gpu_layouts::CloudMarchPushConstants));
    history_pipeline_ =
        create("cloud_history.comp", sizeof(gpu_layouts::CloudHistoryPushConstants));
    shadow_pipeline_ = create("cloud_shadow.comp", sizeof(gpu_layouts::CloudShadowPushConstants));
    shadow_blur_pipeline_ =
        create("cloud_shadow_blur.comp", sizeof(gpu_layouts::CloudShadowPushConstants));
}

bool CloudFeature::create_image(PersistentImage& image, std::uint32_t size, std::uint32_t depth) {
    image = {.image = {device_, device_.create_sampled_image(
                                    {.width = size,
                                     .height = size,
                                     .format = rhi::Format::R8G8B8A8_UNORM,
                                     .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage,
                                     .depth = depth},
                                    {})},
             .rest = rhi::ResourceState::ComputeShaderReadOnly,
             .storage = true};
    return image.handle().valid();
}

bool CloudFeature::ensure_thin_map() {
    if (!thin_map_.handle().valid() && !thin_failed_) {
        thin_failed_ = !create_image(thin_map_, lighting::kCloudThinMapSize, 1);
        if (thin_failed_) {
            AURORE_LOG_WARN("SceneRenderer",
                            "The image of the thin clouds could not be created; the sky has none.");
        }
    }
    return !thin_failed_;
}

bool CloudFeature::ensure_images() {
    if (map_.handle().valid()) {
        return true;
    }
    if (creation_failed_) {
        return false;
    }
    // The map last: it says that all three are there.
    creation_failed_ =
        !(create_image(shape_, lighting::kCloudShapeSize, lighting::kCloudShapeSize) &&
          create_image(detail_, lighting::kCloudDetailSize, lighting::kCloudDetailSize) &&
          create_image(map_, lighting::kCloudMapSize, 1));
    if (creation_failed_) {
        shape_ = {};
        detail_ = {};
        map_ = {};
        AURORE_LOG_WARN("SceneRenderer",
                        "The images of the clouds could not be created; the sky stays empty.");
    }
    return !creation_failed_;
}

bool CloudFeature::ensure_history(std::uint32_t width, std::uint32_t height) {
    const glm::uvec2 size{group_count(width, 2), group_count(height, 2)};
    if (size.x == 0 || size.y == 0) {
        return false;
    }
    if (size == history_size_) {
        return !history_failed_;
    }
    history_ = {}; // the old ones go before the new ones come
    history_key_.reset();
    history_size_ = size;
    history_failed_ = false;
    for (History& history : history_) {
        for (PersistentImage* image : {&history.color, &history.distance}) {
            *image = {.image = {device_,
                                device_.create_sampled_image(
                                    {.width = size.x,
                                     .height = size.y,
                                     .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage},
                                    {})},
                      .rest = rhi::ResourceState::ComputeShaderReadOnly,
                      .storage = true};
            history_failed_ = history_failed_ || !image->handle().valid();
        }
    }
    if (history_failed_) {
        history_ = {};
        AURORE_LOG_WARN("SceneRenderer",
                        "The images of the clouds ({}x{}) could not be created; the sky stays "
                        "empty until the render size changes.",
                        size.x, size.y);
    }
    return !history_failed_;
}

const lighting::CloudSettings* CloudFeature::drawn(const FrameView& frame,
                                                   const FrameInput& input) const noexcept {
    // The march reads the atmosphere's record and lookups.
    const bool drawn = input.clouds != nullptr && march_pipeline_.get().valid() &&
                       !creation_failed_ && !frame.heatmap && frame.stats.atmosphere_active &&
                       lighting::cloud_settings_error(*input.clouds) == nullptr &&
                       lighting::has_clouds(*input.clouds);
    return drawn ? input.clouds : nullptr;
}

lighting::CloudParams CloudFeature::prepare(FrameView& frame, const FrameInput& input,
                                            float volume_distance) {
    const double now = std::isfinite(input.time_seconds) ? input.time_seconds : 0.0;
    const double before = std::exchange(drift_time_, now).value_or(0.0);
    const std::optional<lighting::CloudHistoryKey> last = std::exchange(history_key_, std::nullopt);
    const lighting::CloudSettings* settings = input.clouds;
    if (settings == nullptr || !march_pipeline_.get().valid() ||
        lighting::cloud_settings_error(*settings) != nullptr) {
        return {};
    }
    drift_ = lighting::cloud_drift_after(drift_, settings->wind, now - before);
    history_drift_ += glm::dvec3(settings->wind) * std::max(now - before, 0.0);
    if (drawn(frame, input) == nullptr || !ensure_images()) {
        return {};
    }
    const bool same_size =
        history_size_ == glm::uvec2(group_count(frame.width, 2), group_count(frame.height, 2));
    if (!ensure_history(frame.width, frame.height)) {
        return {};
    }
    key_ = {
        .ev100 = history_ev100(input),
        .width = frame.width,
        .height = frame.height,
        .camera_position = frame.camera.position,
        .camera_forward = glm::normalize(frame.camera.target - frame.camera.position),
    };
    // The volume holds them once this frame's block names it.
    frame.near_clouds_end = frame.near_clouds && frame.stats.fog_volume_bound && images_written()
                                ? volume_distance
                                : 0.0F;
    const float last_near_end = std::exchange(last_near_end_, frame.near_clouds_end);
    // The last frame's march began elsewhere, which only shows with clouds there. A change of
    // weather moves the start a little each frame.
    const float farthest_start = std::max(last_near_end, frame.near_clouds_end);
    const bool other_start =
        std::abs(last_near_end - frame.near_clouds_end) > kOtherStart * farthest_start &&
        lighting::clouds_within(*settings, frame.camera.position.y, farthest_start);
    frame.stats.cloud_history_used =
        same_size && !other_start && history_[history_index_].written() &&
        lighting::cloud_history_usable(last, key_, input.reset_fog_history);
    coverage_ = {settings->low.coverage, settings->high.coverage};
    frame.stats.clouds_active = true;
    params_ = lighting::make_cloud_params(*settings, drift_);
    params_.light_steps = frame.quality.clouds.light_steps;
    if (params_.thin_coverage > 0.0F && !ensure_thin_map()) {
        params_.thin_coverage = 0.0F;
    }
    return params_;
}

lighting::CloudShadowParams CloudFeature::prepare_shadow(FrameView& frame, const FrameInput& input,
                                                         const lighting::AtmosphereParams& air) {
    shadow_wanted_ = false;
    frame.cloud_shadows = false;
    if (!frame.stats.clouds_active || !lighting::has_deep_clouds(*input.clouds)) {
        return {};
    }
    const std::uint32_t size = frame.quality.clouds.shadow_size;
    lighting::CloudShadowParams params = lighting::make_cloud_shadow_params(
        *input.clouds, frame.camera.position,
        {air.sun_direction[0], air.sun_direction[1], air.sun_direction[2]}, size);
    if (!(params.inverse_extent > 0.0F)) {
        return params; // no sun, no shadow
    }
    if (size != shadow_size_) {
        shadow_ = {}; // the old one goes before the new one comes
        shadow_size_ = size;
        shadow_ = {
            .image = {device_, device_.create_sampled_image(
                                   {.width = size,
                                    .height = size,
                                    .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage},
                                   {})},
            .storage = true};
        if (!shadow_.handle().valid()) {
            AURORE_LOG_WARN("SceneRenderer",
                            "The shadow map of the clouds ({}x{}) could not be created; they cast "
                            "no shadow until the quality changes.",
                            size, size);
        }
    }
    if (!shadow_.handle().valid()) {
        return params;
    }
    shadow_wanted_ = true;
    planet_radius_ = air.bottom_radius / lighting::kAtmosphereKilometresPerSceneUnit;
    shadow_steps_ = has_clock(air) ? kShadowStepsWithClock : kShadowSteps;
    frame.cloud_shadows = shadow_.written;
    params.flags = frame.cloud_shadows ? gpu_layouts::kCloudShadowReadable : 0U;
    return params;
}

std::optional<SkyClouds> CloudFeature::sky_clouds(const FrameView& frame) const noexcept {
    if (!frame.stats.clouds_active || !images_written() || !map_coverage_.has_value()) {
        return std::nullopt;
    }
    SkyClouds clouds{.params = params_,
                     .map_coverage = *map_coverage_,
                     .camera_position = frame.camera.position};
    if (!thin_map_.written) {
        clouds.params.thin_coverage = 0.0F;
    }
    return clouds;
}

void CloudFeature::import_images(rg::RenderGraph& graph, FrameTextures& textures) const {
    if (!textures.cloud_map.valid()) {
        textures.cloud_shape = shape_.import_into(graph, "cloud shape");
        textures.cloud_detail = detail_.import_into(graph, "cloud detail");
        textures.cloud_map = map_.import_into(graph, "cloud map");
        if (thin_map_.handle().valid()) {
            textures.cloud_thin = thin_map_.import_into(graph, "thin clouds");
        }
        if (shadow_wanted_) {
            textures.cloud_shadow = shadow_.import_into(graph, "cloud shadows");
        }
    }
}

std::vector<rhi::BindGroupResource> CloudFeature::resources(const FrameView& frame) const {
    return {{"clouds", frame.cloud_record},
            {"map", rhi::SampledTextureView{.image = map_.handle()}},
            {"shape", rhi::SampledTextureView{.image = shape_.handle()}},
            {"detail", rhi::SampledTextureView{.image = detail_.handle()}},
            {"linear_repeat", rhi::StaticSampler::LinearRepeat}};
}

rhi::BindGroupResource CloudFeature::thin_resource(const FrameView& frame) const {
    return {"thin", rhi::SampledTextureView{.image = thin_map_.written ? thin_map_.handle()
                                                                       : frame.black_image}};
}

void CloudFeature::add_image_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                    const FrameView& frame) {
    if (!frame.stats.clouds_active) {
        return;
    }
    import_images(graph, textures);
    const rg::GraphImageHandle shape = textures.cloud_shape;
    const rg::GraphImageHandle detail = textures.cloud_detail;
    const rg::GraphImageHandle map = textures.cloud_map;
    if (!shape_.written || !detail_.written) {
        graph.add_pass({.name = "Cloud noise",
                        .kind = rg::PassKind::Compute,
                        .images = {{.image = shape, .usage = rg::Usage::ComputeWrite},
                                   {.image = detail, .usage = rg::Usage::ComputeWrite}},
                        .execute = [this](rhi::CommandList& cmd) {
                            record_noise(cmd, shape_, gpu_layouts::kCloudNoiseShape,
                                         lighting::kCloudShapeSize);
                            record_noise(cmd, detail_, gpu_layouts::kCloudNoiseDetail,
                                         lighting::kCloudDetailSize);
                        }});
    }
    if (map_coverage_ != coverage_) {
        graph.add_pass({.name = "Cloud map",
                        .kind = rg::PassKind::Compute,
                        .images = {{.image = map, .usage = rg::Usage::ComputeWrite}},
                        .execute = [this](rhi::CommandList& cmd) { record_map(cmd); }});
    }
    if (params_.thin_coverage > 0.0F && !thin_map_.written) {
        graph.add_pass(
            {.name = "Cloud thin map",
             .kind = rg::PassKind::Compute,
             .images = {{.image = textures.cloud_thin, .usage = rg::Usage::ComputeWrite}},
             .execute = [this](rhi::CommandList& cmd) { record_thin_map(cmd); }});
    }
    if (!shadow_wanted_) {
        return;
    }
    shadow_marched_ = false;
    const rg::GraphImageHandle sharp = graph.create_image(
        "sharp cloud shadows",
        {.width = shadow_size_, .height = shadow_size_, .format = SceneRenderer::kHdrColorFormat});
    graph.add_pass({.name = "Cloud shadows",
                    .kind = rg::PassKind::Compute,
                    .images = {{.image = map, .usage = rg::Usage::ComputeRead},
                               {.image = shape, .usage = rg::Usage::ComputeRead},
                               {.image = detail, .usage = rg::Usage::ComputeRead},
                               {.image = sharp, .usage = rg::Usage::ComputeWrite}},
                    .execute = [this, &graph, &frame, sharp](rhi::CommandList& cmd) {
                        record_shadow(cmd, frame, graph.image(sharp));
                    }});
    graph.add_pass({.name = "Cloud shadow blur",
                    .kind = rg::PassKind::Compute,
                    .images = {{.image = sharp, .usage = rg::Usage::ComputeRead},
                               {.image = textures.cloud_shadow, .usage = rg::Usage::ComputeWrite}},
                    .execute = [this, &graph, sharp](rhi::CommandList& cmd) {
                        record_shadow_blur(cmd, graph.image(sharp));
                    }});
}

void CloudFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures, FrameView& frame) {
    if (!frame.stats.clouds_active) {
        return;
    }
    marched_ = false;
    const std::uint32_t covers = frame.quality.clouds.every_pixel ? 2 : 4; // pixels of the scene
    const rg::TransientImageDesc marched{.width = group_count(frame.width, covers),
                                         .height = group_count(frame.height, covers),
                                         .format = SceneRenderer::kHdrColorFormat};
    const rg::GraphImageHandle color = graph.create_image("marched clouds", marched);
    const rg::GraphImageHandle distance = graph.create_image("marched cloud distance", marched);
    const auto images = [&graph, color, distance, depth = textures.scene_depth] {
        return March{.scene_depth = graph.image(depth),
                     .color = graph.image(color),
                     .distance = graph.image(distance)};
    };
    rg::PassDesc march{
        .name = "Cloud march",
        .kind = rg::PassKind::Compute,
        .images = {{.image = textures.cloud_map, .usage = rg::Usage::ComputeRead},
                   {.image = textures.cloud_shape, .usage = rg::Usage::ComputeRead},
                   {.image = textures.cloud_detail, .usage = rg::Usage::ComputeRead},
                   {.image = textures.transmittance, .usage = rg::Usage::ComputeRead},
                   {.image = textures.scene_depth, .usage = rg::Usage::ComputeRead},
                   {.image = color, .usage = rg::Usage::ComputeWrite},
                   {.image = distance, .usage = rg::Usage::ComputeWrite}},
        .execute = [this, &frame, images](rhi::CommandList& cmd) {
            record_march(cmd, frame, images());
        }};
    if (const rg::GraphBufferHandle sky = textures.clear_sky_diffuse.valid()
                                              ? textures.clear_sky_diffuse
                                              : textures.environment_diffuse;
        sky.valid()) {
        march.buffers.push_back({.buffer = sky, .usage = rg::Usage::ComputeRead});
    }
    if (textures.cloud_shadow.valid()) {
        march.images.push_back({.image = textures.cloud_shadow, .usage = rg::Usage::ComputeRead});
    }
    if (params_.thin_coverage > 0.0F) {
        march.images.push_back({.image = textures.cloud_thin, .usage = rg::Usage::ComputeRead});
    }
    if (textures.exposure.valid()) {
        march.buffers.push_back({.buffer = textures.exposure, .usage = rg::Usage::ComputeRead});
    }
    graph.add_pass(std::move(march));

    const History& target = history_[history_index_ ^ 1U];
    textures.cloud_color = target.color.import_into(graph, "clouds");
    textures.cloud_distance = target.distance.import_into(graph, "cloud distance");
    rg::PassDesc average{
        .name = "Cloud history",
        .kind = rg::PassKind::Compute,
        .images = {{.image = color, .usage = rg::Usage::ComputeRead},
                   {.image = distance, .usage = rg::Usage::ComputeRead},
                   {.image = textures.scene_depth, .usage = rg::Usage::ComputeRead},
                   {.image = textures.cloud_color, .usage = rg::Usage::ComputeWrite},
                   {.image = textures.cloud_distance, .usage = rg::Usage::ComputeWrite}},
        .execute = [this, &frame, images](rhi::CommandList& cmd) {
            record_history(cmd, frame, images());
        }};
    if (frame.stats.cloud_history_used) {
        const History& last = history_[history_index_];
        average.images.push_back({.image = last.color.import_into(graph, "last clouds"),
                                  .usage = rg::Usage::ComputeRead});
        average.images.push_back({.image = last.distance.import_into(graph, "last cloud distance"),
                                  .usage = rg::Usage::ComputeRead});
    }
    if (textures.exposure.valid()) {
        average.buffers.push_back({.buffer = textures.exposure, .usage = rg::Usage::ComputeRead});
    }
    graph.add_pass(std::move(average));
}

void CloudFeature::record_noise(rhi::CommandList& cmd, PersistentImage& image, std::uint32_t kind,
                                std::uint32_t size) {
    const rhi::PipelineHandle pipeline = noise_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"destination", rhi::StorageTextureView{.image = image.handle()}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Cloud noise pass not recorded: {}", error.what());
        return;
    }
    const gpu_layouts::CloudNoisePushConstants push{.kind = kind, .size = size};
    cmd.push_constants(pipeline, &push, sizeof(push));
    const std::uint32_t groups = group_count(size, kNoiseGroupEdge);
    cmd.dispatch(groups, groups, groups);
    image.written = true;
}

void CloudFeature::record_map(rhi::CommandList& cmd) {
    const rhi::PipelineHandle pipeline = map_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"destination", rhi::StorageTextureView{.image = map_.handle()}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Cloud map pass not recorded: {}", error.what());
        return; // the previous map, if any, stays
    }
    const gpu_layouts::CloudMapPushConstants push{.coverage = {coverage_.x, coverage_.y},
                                                  .size = lighting::kCloudMapSize};
    cmd.push_constants(pipeline, &push, sizeof(push));
    const std::uint32_t groups = group_count(lighting::kCloudMapSize, kGroupEdge);
    cmd.dispatch(groups, groups, 1);
    map_.written = true;
    map_coverage_ = coverage_;
}

void CloudFeature::record_thin_map(rhi::CommandList& cmd) {
    const rhi::PipelineHandle pipeline = thin_map_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"destination", rhi::StorageTextureView{.image = thin_map_.handle()}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Cloud thin map pass not recorded: {}", error.what());
        return;
    }
    const gpu_layouts::CloudThinMapPushConstants push{.size = lighting::kCloudThinMapSize};
    cmd.push_constants(pipeline, &push, sizeof(push));
    const std::uint32_t groups = group_count(lighting::kCloudThinMapSize, kGroupEdge);
    cmd.dispatch(groups, groups, 1);
    thin_map_.written = true;
}

void CloudFeature::record_shadow(rhi::CommandList& cmd, const FrameView& frame,
                                 rhi::ImageHandle destination) {
    if (!images_written()) {
        return;
    }
    const rhi::PipelineHandle pipeline = shadow_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        std::vector<rhi::BindGroupResource> values = resources(frame);
        values.insert(values.end(),
                      {{"shadow", frame.cloud_shadow_record},
                       {"destination", rhi::StorageTextureView{.image = destination}}});
        cmd.bind_group(pipeline, "pass", values);
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Cloud shadow pass not recorded: {}", error.what());
        return;
    }
    const gpu_layouts::CloudShadowPushConstants push{
        .size = shadow_size_, .radius = planet_radius_, .most_steps = shadow_steps_};
    cmd.push_constants(pipeline, &push, sizeof(push));
    const std::uint32_t groups = group_count(shadow_size_, kGroupEdge);
    cmd.dispatch(groups, groups, 1);
    shadow_marched_ = true;
}

void CloudFeature::record_shadow_blur(rhi::CommandList& cmd, rhi::ImageHandle source) {
    if (!shadow_marched_) {
        return;
    }
    const rhi::PipelineHandle pipeline = shadow_blur_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"source", rhi::SampledTextureView{.image = source}},
                        {"destination", rhi::StorageTextureView{.image = shadow_.handle()}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Cloud shadow blur pass not recorded: {}", error.what());
        return;
    }
    const gpu_layouts::CloudShadowPushConstants push{.size = shadow_size_,
                                                     .radius = planet_radius_};
    cmd.push_constants(pipeline, &push, sizeof(push));
    const std::uint32_t groups = group_count(shadow_size_, kGroupEdge);
    cmd.dispatch(groups, groups, 1);
    shadow_.written = true;
}

void CloudFeature::record_march(rhi::CommandList& cmd, const FrameView& frame,
                                const March& images) {
    // The atmosphere writes its lookups before the sky view.
    if (!images_written() || !frame.sky_view_written) {
        return;
    }
    const rhi::PipelineHandle pipeline = march_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "frame", frame.frame_block);
        std::vector<rhi::BindGroupResource> values = resources(frame);
        values.push_back(thin_resource(frame));
        values.insert(values.end(),
                      {{"scene_depth", rhi::SampledTextureView{.image = images.scene_depth}},
                       {"color", rhi::StorageTextureView{.image = images.color}},
                       {"distance", rhi::StorageTextureView{.image = images.distance}}});
        cmd.bind_group(pipeline, "pass", values);
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Cloud march pass not recorded: {}", error.what());
        return;
    }
    const lighting::FogViewRays rays = lighting::fog_view_rays(frame.camera);
    const CloudQuality& quality = frame.quality.clouds;
    const std::uint32_t quad = quality.every_pixel ? 1 : 2;
    const std::uint64_t pixels = std::uint64_t{quad} * quad;
    gpu_layouts::CloudMarchPushConstants push{};
    put_vec3(push.camera_position, rays.position);
    put_vec3(push.ray_centre, rays.centre);
    put_vec3(push.ray_right, rays.right);
    put_vec3(push.ray_up, rays.up);
    push.width = group_count(frame.width, 2 * quad);
    push.height = group_count(frame.height, 2 * quad);
    push.scene_width = frame.width;
    push.scene_height = frame.height;
    const glm::vec2 depth = reverse_z_depth_terms(frame.camera);
    push.depth_scale = depth.x;
    push.depth_offset = depth.y;
    // Each pixel goes on from its own last start, whichever frame that was.
    push.jitter = lighting::cloud_ray_jitter(frame_index_ / pixels);
    push.step_scale = quality.step_scale;
    push.quad = quad;
    push.pattern = static_cast<std::uint32_t>(frame_index_ % pixels);
    push.max_steps = quality.max_steps;
    push.start = frame.near_clouds_end;
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(group_count(push.width, kGroupEdge), group_count(push.height, kGroupEdge), 1);
    marched_ = true;
}

void CloudFeature::record_history(rhi::CommandList& cmd, FrameView& frame, const March& images) {
    if (!marched_) {
        return;
    }
    const std::uint32_t target_index = history_index_ ^ 1U;
    History& target = history_[target_index];
    const History& last = history_[history_index_];
    const bool use_history = frame.stats.cloud_history_used;
    const auto last_or_black = [&](const PersistentImage& image) {
        return rhi::SampledTextureView{.image = use_history ? image.handle() : frame.black_image};
    };
    const rhi::PipelineHandle pipeline = history_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"marched_color", rhi::SampledTextureView{.image = images.color}},
                        {"marched_distance", rhi::SampledTextureView{.image = images.distance}},
                        {"previous_color", last_or_black(last.color)},
                        {"previous_distance", last_or_black(last.distance)},
                        {"scene_depth", rhi::SampledTextureView{.image = images.scene_depth}},
                        {"exposure", frame.exposure},
                        {"color", rhi::StorageTextureView{.image = target.color.handle()}},
                        {"distance", rhi::StorageTextureView{.image = target.distance.handle()}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Cloud history pass not recorded: {}", error.what());
        return;
    }
    const lighting::FogViewRays rays = lighting::fog_view_rays(frame.camera);
    gpu_layouts::CloudHistoryPushConstants push{};
    put_vec3(push.ray_centre, rays.centre);
    put_vec3(push.ray_right, rays.right);
    put_vec3(push.ray_up, rays.up);
    push.width = history_size_.x;
    push.height = history_size_.y;
    push.scene_width = frame.width;
    push.scene_height = frame.height;
    const glm::vec2 depth = reverse_z_depth_terms(frame.camera);
    push.depth_scale = depth.x;
    push.depth_offset = depth.y;
    push.flags = (use_history ? gpu_layouts::kCloudHistoryUsable : 0U) |
                 (frame.quality.clouds.every_pixel ? 0U : gpu_layouts::kCloudHistoryQuads);
    if (use_history) {
        const glm::mat3 to_previous = lighting::fog_reprojection_matrix(history_rays_);
        put_vec3(push.to_previous_origin,
                 rays.position - history_rays_.position - glm::vec3(history_drift_));
        put_vec3(push.to_previous_row0, glm::row(to_previous, 0));
        put_vec3(push.to_previous_row1, glm::row(to_previous, 1));
        put_vec3(push.to_previous_row2, glm::row(to_previous, 2));
    }
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(group_count(push.width, kGroupEdge), group_count(push.height, kGroupEdge), 1);
    // This frame is the next one's history.
    target.color.written = true;
    target.distance.written = true;
    history_index_ = target_index;
    history_key_ = key_;
    history_rays_ = rays;
    history_drift_ = glm::dvec3(0.0);
    ++frame_index_;
    frame.stats.clouds_recorded = true;
}

} // namespace aurore::scene_renderer
