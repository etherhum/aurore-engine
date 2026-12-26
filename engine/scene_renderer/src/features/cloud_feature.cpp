#include "cloud_feature.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/lighting/fog.hpp>

#include <cmath>
#include <exception>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <string_view>
#include <utility>

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

constexpr std::uint32_t kNoiseGroupEdge = 4; // numthreads(4, 4, 4) of cloud_noise
constexpr std::uint32_t kGroupEdge = 8;      // numthreads(8, 8, 1) of the others

void put_vec3(float (&destination)[3], const glm::vec3& value) noexcept {
    destination[0] = value.x;
    destination[1] = value.y;
    destination[2] = value.z;
}

} // namespace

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
    march_pipeline_ = create("cloud_march.comp", sizeof(gpu_layouts::CloudMarchPushConstants));
}

bool CloudFeature::ensure_images() {
    if (map_.handle().valid()) {
        return true;
    }
    if (creation_failed_) {
        return false;
    }
    const auto create = [&](PersistentImage& image, std::uint32_t size, std::uint32_t depth) {
        image = {
            .image = {device_, device_.create_sampled_image(
                                   {.width = size,
                                    .height = size,
                                    .format = rhi::Format::R8G8B8A8_UNORM,
                                    .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage,
                                    .depth = depth},
                                   {})},
            .rest = rhi::ResourceState::ComputeShaderReadOnly,
            .storage = true};
        return image.handle().valid();
    };
    // The map last: it says that all three are there.
    creation_failed_ = !(create(shape_, lighting::kCloudShapeSize, lighting::kCloudShapeSize) &&
                         create(detail_, lighting::kCloudDetailSize, lighting::kCloudDetailSize) &&
                         create(map_, lighting::kCloudMapSize, 1));
    if (creation_failed_) {
        shape_ = {};
        detail_ = {};
        map_ = {};
        AURORE_LOG_WARN("SceneRenderer",
                        "The images of the clouds could not be created; the sky stays empty.");
    }
    return !creation_failed_;
}

lighting::CloudParams CloudFeature::prepare(FrameView& frame, const FrameInput& input) {
    const double now = std::isfinite(input.time_seconds) ? input.time_seconds : 0.0;
    const double before = std::exchange(drift_time_, now).value_or(0.0);
    const lighting::CloudSettings* settings = input.clouds;
    if (settings == nullptr || !march_pipeline_.get().valid() ||
        lighting::cloud_settings_error(*settings) != nullptr) {
        return {};
    }
    drift_ = lighting::cloud_drift_after(drift_, settings->wind, now - before);
    // The march reads the atmosphere's record and lookups.
    if (!frame.stats.atmosphere_active || !lighting::has_clouds(*settings) || !ensure_images()) {
        return {};
    }
    coverage_ = {settings->low.coverage, settings->high.coverage};
    frame.stats.clouds_active = true;
    return lighting::make_cloud_params(*settings, drift_);
}

void CloudFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures, FrameView& frame) {
    if (!frame.stats.clouds_active) {
        return;
    }
    const rg::GraphImageHandle shape = shape_.import_into(graph, "cloud shape");
    const rg::GraphImageHandle detail = detail_.import_into(graph, "cloud detail");
    const rg::GraphImageHandle map = map_.import_into(graph, "cloud map");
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

    const rg::TransientImageDesc half{.width = group_count(frame.width, 2),
                                      .height = group_count(frame.height, 2),
                                      .format = SceneRenderer::kHdrColorFormat};
    textures.cloud_color = graph.create_image("cloud color", half);
    textures.cloud_distance = graph.create_image("cloud distance", half);
    rg::PassDesc march{
        .name = "Cloud march",
        .kind = rg::PassKind::Compute,
        .images = {{.image = map, .usage = rg::Usage::ComputeRead},
                   {.image = shape, .usage = rg::Usage::ComputeRead},
                   {.image = detail, .usage = rg::Usage::ComputeRead},
                   {.image = textures.transmittance, .usage = rg::Usage::ComputeRead},
                   {.image = textures.scene_depth, .usage = rg::Usage::ComputeRead},
                   {.image = textures.cloud_color, .usage = rg::Usage::ComputeWrite},
                   {.image = textures.cloud_distance, .usage = rg::Usage::ComputeWrite}},
        .execute = [this, &graph, &frame, depth = textures.scene_depth,
                    color = textures.cloud_color,
                    distance = textures.cloud_distance](rhi::CommandList& cmd) {
            record_march(cmd, frame, graph.image(depth), graph.image(color), graph.image(distance));
        }};
    if (textures.environment_diffuse.valid()) {
        march.buffers.push_back(
            {.buffer = textures.environment_diffuse, .usage = rg::Usage::ComputeRead});
    }
    graph.add_pass(std::move(march));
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

void CloudFeature::record_march(rhi::CommandList& cmd, FrameView& frame,
                                rhi::ImageHandle scene_depth, rhi::ImageHandle color,
                                rhi::ImageHandle distance) const {
    // The atmosphere writes its lookups before the sky view.
    if (!images_written() || !frame.sky_view_written) {
        return;
    }
    const rhi::PipelineHandle pipeline = march_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "frame", frame.frame_block);
        cmd.bind_group(pipeline, "pass",
                       {{"clouds", frame.cloud_record},
                        {"map", rhi::SampledTextureView{.image = map_.handle()}},
                        {"shape", rhi::SampledTextureView{.image = shape_.handle()}},
                        {"detail", rhi::SampledTextureView{.image = detail_.handle()}},
                        {"linear_repeat", rhi::StaticSampler::LinearRepeat},
                        {"scene_depth", rhi::SampledTextureView{.image = scene_depth}},
                        {"color", rhi::StorageTextureView{.image = color}},
                        {"distance", rhi::StorageTextureView{.image = distance}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Cloud march pass not recorded: {}", error.what());
        return;
    }
    const lighting::FogViewRays rays = lighting::fog_view_rays(
        glm::inverse(frame.camera.view_projection()), frame.camera.position);
    const float range = frame.camera.far_plane - frame.camera.near_plane;
    gpu_layouts::CloudMarchPushConstants push{};
    put_vec3(push.camera_position, rays.position);
    put_vec3(push.ray_centre, rays.centre);
    put_vec3(push.ray_right, rays.right);
    put_vec3(push.ray_up, rays.up);
    push.width = group_count(frame.width, 2);
    push.height = group_count(frame.height, 2);
    push.scene_width = frame.width;
    push.scene_height = frame.height;
    // core::perspective_reverse_z's two depth terms.
    push.depth_scale = frame.camera.far_plane * frame.camera.near_plane / range;
    push.depth_offset = frame.camera.near_plane / range;
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(group_count(push.width, kGroupEdge), group_count(push.height, kGroupEdge), 1);
    frame.stats.clouds_recorded = true;
}

} // namespace aurore::scene_renderer
