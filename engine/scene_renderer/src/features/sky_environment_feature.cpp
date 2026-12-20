#include "sky_environment_feature.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/gpu_layouts/atmosphere.hpp>
#include <aurore/gpu_layouts/environment.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/descriptor.hpp>

#include <exception>
#include <format>
#include <tuple>
#include <utility>

#include "../environment_passes.hpp"

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

constexpr std::uint32_t kSourceFace = kSkyEnvironmentSourceFaceSize;
constexpr std::uint32_t kSourceMips = rhi::sampled_image_full_chain(kSourceFace, kSourceFace);
constexpr std::uint32_t kFacesPerStep = 2; // of level 1

// Mip `mip` of a cube, all six faces.
[[nodiscard]] constexpr rhi::ImageSubresourceRange cube_level(std::uint32_t mip) noexcept {
    return {.base_mip = mip, .mip_count = 1, .base_layer = 0, .layer_count = rhi::kCubeFaceCount};
}

} // namespace

SkyEnvironmentFeature::SkyEnvironmentFeature(rhi::Device& device,
                                             shader_system::ShaderLibrary& shaders, bool enabled)
    : device_(device) {
    if (!enabled) {
        return;
    }
    const auto create = [&](const char* shader, std::size_t push_size) -> OwnedPipeline {
        return {device, device.create_compute_pipeline(
                            {.compute_shader = shaders.load(shader),
                             .push_constant_size = static_cast<std::uint32_t>(push_size)})};
    };
    brdf_pipeline_ = create("environment_brdf_lookup.comp", sizeof(gpu_layouts::BrdfPushConstants));
    sky_cube_pipeline_ =
        create("atmosphere_sky_cube.comp", sizeof(gpu_layouts::SkyCubePushConstants));
    downsample_pipeline_ =
        create("environment_cube_downsample.comp", sizeof(gpu_layouts::FaceSizePushConstants));
    prefilter_pipeline_ =
        create("environment_prefilter.comp", sizeof(gpu_layouts::PrefilterPushConstants));
    diffuse_pipeline_ = create("environment_diffuse_projection.comp",
                               sizeof(gpu_layouts::DiffuseProjectionPushConstants));
}

bool SkyEnvironmentFeature::create_resources(Environment& target) {
    const auto ensure = [this](PersistentImage& image, std::uint32_t edge, std::uint32_t mips,
                               std::uint32_t layers, rhi::ResourceState rest) {
        if (!image.handle().valid()) {
            image = {.image = {device_,
                               device_.create_sampled_image(
                                   {.width = edge,
                                    .height = edge,
                                    .mip_levels = mips,
                                    .array_layers = layers,
                                    .cube = layers == rhi::kCubeFaceCount,
                                    .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage},
                                   {})},
                     .rest = rest,
                     .storage = true};
        }
        return image.handle().valid();
    };
    try {
        if (!ensure(brdf_lookup_, lighting::kEnvironmentBrdfLookupSize, 1, 1,
                    rhi::ResourceState::ShaderReadOnly) ||
            !ensure(source_, kSourceFace, kSourceMips, rhi::kCubeFaceCount,
                    rhi::ResourceState::ComputeShaderReadOnly) ||
            !ensure(target.specular, lighting::kEnvironmentSpecularFaceSize,
                    lighting::kEnvironmentSpecularMipCount, rhi::kCubeFaceCount,
                    rhi::ResourceState::ShaderReadOnly)) {
            AURORE_LOG_ERROR("SceneRenderer", "Sky environment images not created");
            return false;
        }
        if (!target.diffuse.get().valid()) {
            target.diffuse = {device_,
                              device_.create_buffer({.size = lighting::kEnvironmentDiffuseShSize,
                                                     .usage = rhi::BufferUsage::StorageBuffer,
                                                     .memory = rhi::MemoryUsage::GpuOnly})};
        }
        if (!target.diffuse.get().valid()) {
            AURORE_LOG_ERROR("SceneRenderer", "Sky environment diffuse buffer not created");
            return false;
        }
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Sky environment not built: {}", error.what());
        return false;
    }
    return true;
}

bool SkyEnvironmentFeature::finish_build() noexcept {
    if (!build_active_ || (!build_failed_ && steps_done_ < kSkyEnvironmentSteps)) {
        return false;
    }
    build_active_ = false;
    if (build_failed_) {
        return false;
    }
    environments_[building_].complete = true;
    if (lit_ == building_) {
        AURORE_LOG_INFO("SceneRenderer", "Sky environment built in one frame");
        return false;
    }
    AURORE_LOG_DEBUG("SceneRenderer", "Sky environment rebuilt over {} frames",
                     kSkyEnvironmentSteps);
    lit_ = building_;
    return true;
}

EnvironmentRecord
SkyEnvironmentFeature::prepare(FrameStats& stats,
                               const std::optional<lighting::AtmosphereParams>& sky_view) {
    steps_ = {};
    stats.sky_environment_rebuilt = finish_build(); // a first build was already shown
    if (!build_active_ && sky_view.has_value() &&
        !(attempted_.has_value() && same_sky_lighting(*attempted_, *sky_view))) {
        attempted_ = *sky_view;
        building_ = environments_[lit_].complete ? lit_ ^ 1U : lit_;
        Environment& target = environments_[building_];
        target.complete = false;
        target.sky = *sky_view;
        steps_done_ = 0;
        build_failed_ = false;
        build_active_ = create_resources(target);
    }
    const bool first_build = build_active_ && building_ == lit_;
    if (first_build) {
        // All of it, again if the last frame's graph never ran.
        steps_ = {.first = 0, .end = kSkyEnvironmentSteps};
        stats.sky_environment_rebuilt = true;
    } else if (build_active_) {
        steps_ = {.first = steps_done_, .end = steps_done_ + 1};
    }
    lights_frame_ = first_build || environments_[lit_].complete;
    if (!lights_frame_) {
        return {};
    }
    return {.active = true,
            .cube = environments_[lit_].specular.handle(),
            .mip_count = lighting::kEnvironmentSpecularMipCount,
            .brdf_lookup = brdf_lookup_.handle(),
            // The diffuse coefficients stay on the GPU: diffuse() replaces the record's zeros.
            .params = lighting::make_environment_params(lighting::DiffuseSh{},
                                                        lighting::kEnvironmentSpecularMipCount),
            .background = false};
}

bool SkyEnvironmentFeature::outdated(const lighting::AtmosphereParams& sky) const noexcept {
    return (attempted_.has_value() && !same_sky_lighting(*attempted_, sky)) ||
           (environments_[lit_].complete && !same_sky_lighting(environments_[lit_].sky, sky));
}

void SkyEnvironmentFeature::forget() noexcept {
    rebuild();
    for (Environment& environment : environments_) {
        environment.complete = false;
    }
}

void SkyEnvironmentFeature::rebuild() noexcept {
    (void)finish_build();
    build_active_ = false;
    attempted_.reset();
}

void SkyEnvironmentFeature::record(const std::function<void()>& work) {
    if (build_failed_) {
        return;
    }
    try {
        work();
    } catch (const std::exception& error) {
        build_failed_ = true;
        AURORE_LOG_ERROR("SceneRenderer", "Sky environment pass not recorded: {}", error.what());
    }
}

void SkyEnvironmentFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                       const AtmosphereFeature& atmosphere) {
    const auto import_environment = [&](const Environment& environment) {
        return std::pair{
            environment.specular.import_into(graph, "sky specular", rhi::kCubeFaceCount,
                                             lighting::kEnvironmentSpecularMipCount),
            graph.import_buffer("sky diffuse",
                                {.buffer = environment.diffuse.get(),
                                 .initial_state = environment.diffuse_written
                                                      ? rhi::ResourceState::ShaderReadOnly
                                                      : rhi::ResourceState::Undefined})};
    };
    if (lights_frame_) {
        // Also in a frame that builds nothing: its fog reads the coefficients in a compute shader,
        // and the buffer has to rest where a later build's write waits for that.
        std::tie(textures.environment_specular, textures.environment_diffuse) =
            import_environment(environments_[lit_]);
        textures.environment_brdf = brdf_lookup_.import_into(graph, "environment BRDF");
    }
    if (steps_.first == steps_.end) {
        return;
    }
    Target target{
        .source = source_.import_into(graph, "sky source cube", rhi::kCubeFaceCount, kSourceMips),
        .specular = textures.environment_specular,
        .diffuse = textures.environment_diffuse};
    if (building_ != lit_) {
        std::tie(target.specular, target.diffuse) = import_environment(environments_[building_]);
    } else if (!brdf_lookup_.written) {
        graph.add_pass(
            {.name = "Environment BRDF",
             .kind = rg::PassKind::Compute,
             .images = {{.image = textures.environment_brdf, .usage = rg::Usage::ComputeWrite}},
             .execute = [this](rhi::CommandList& cmd) {
                 record([&] {
                     dispatch_brdf_lookup(cmd, brdf_pipeline_.get(), brdf_lookup_.handle());
                     brdf_lookup_.written = true;
                 });
             }});
    }

    const bool whole = steps_.end - steps_.first == kSkyEnvironmentSteps;
    const std::uint32_t step = steps_.first;
    if (step == 0) {
        add_source_passes(graph, textures, target, atmosphere);
        add_prefilter_pass(graph, target, 0);
    }
    if (whole) {
        add_prefilter_pass(graph, target, 1);
    } else if (step > 0 && step < kSkyEnvironmentSteps - 1) {
        add_prefilter_pass(graph, target, 1, (step - 1) * kFacesPerStep, kFacesPerStep);
    }
    if (steps_.end == kSkyEnvironmentSteps) {
        for (std::uint32_t level = 2; level < lighting::kEnvironmentSpecularMipCount; ++level) {
            add_prefilter_pass(graph, target, level);
        }
    }
}

void SkyEnvironmentFeature::add_source_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                              const Target& target,
                                              const AtmosphereFeature& atmosphere) {
    atmosphere.import_sky_view(graph, textures);
    graph.add_pass({.name = "Sky cube",
                    .kind = rg::PassKind::Compute,
                    .images = {{.image = textures.sky_view, .usage = rg::Usage::ComputeRead},
                               {.image = target.source,
                                .usage = rg::Usage::ComputeWrite,
                                .range = cube_level(0)}},
                    .execute = [this, sky_view = atmosphere.sky_view()](rhi::CommandList& cmd) {
                        record([&] {
                            const lighting::AtmosphereParams& sky = environments_[building_].sky;
                            const gpu_layouts::SkyCubePushConstants push{
                                .camera_position = {sky.camera_position[0], sky.camera_position[1],
                                                    sky.camera_position[2]},
                                .face_size = kSourceFace,
                                .sun_direction = {sky.sun_direction[0], sky.sun_direction[1],
                                                  sky.sun_direction[2]},
                                .bottom_radius = sky.bottom_radius,
                                .sun_illuminance = {sky.sun_illuminance[0], sky.sun_illuminance[1],
                                                    sky.sun_illuminance[2]},
                                ._pad0 = 0.0F};
                            const rhi::PipelineHandle pipeline = sky_cube_pipeline_.get();
                            cmd.bind_pipeline(pipeline);
                            cmd.bind_group(pipeline, "pass",
                                           {{"skyView", rhi::SampledTextureView{.image = sky_view}},
                                            {"destination",
                                             rhi::StorageTextureView{.image = source_.handle()}},
                                            {"linear_clamp", rhi::StaticSampler::LinearClamp}});
                            cmd.push_constants(pipeline, &push, sizeof(push));
                            cmd.dispatch(environment_groups(kSourceFace),
                                         environment_groups(kSourceFace), rhi::kCubeFaceCount);
                            source_.written = true;
                        });
                    }});
    for (std::uint32_t mip = 1; mip < kSourceMips; ++mip) {
        graph.add_pass({.name = std::format("Sky cube mip {}", mip),
                        .kind = rg::PassKind::Compute,
                        .images = {{.image = target.source,
                                    .usage = rg::Usage::ComputeRead,
                                    .range = cube_level(mip - 1)},
                                   {.image = target.source,
                                    .usage = rg::Usage::ComputeWrite,
                                    .range = cube_level(mip)}},
                        .execute = [this, mip](rhi::CommandList& cmd) {
                            record([&] {
                                dispatch_cube_downsample(cmd, downsample_pipeline_.get(),
                                                         source_.handle(), kSourceFace, mip);
                            });
                        }});
    }
    graph.add_pass({.name = "Sky diffuse",
                    .kind = rg::PassKind::Compute,
                    .images = {{.image = target.source, .usage = rg::Usage::ComputeRead}},
                    .buffers = {{.buffer = target.diffuse, .usage = rg::Usage::ComputeWrite}},
                    .execute = [this](rhi::CommandList& cmd) {
                        record([&] {
                            Environment& environment = environments_[building_];
                            const gpu_layouts::DiffuseProjectionPushConstants push{
                                .face_size = kSkyEnvironmentDiffuseFaceSize,
                                .lod = static_cast<float>(kSkyEnvironmentDiffuseMip)};
                            const rhi::PipelineHandle pipeline = diffuse_pipeline_.get();
                            cmd.bind_pipeline(pipeline);
                            cmd.bind_group(
                                pipeline, "pass",
                                {{"source", rhi::SampledTextureView{.image = source_.handle(),
                                                                    .mip_count = kSourceMips}},
                                 {"coefficients",
                                  rhi::BufferRange{.buffer = environment.diffuse.get(),
                                                   .size = lighting::kEnvironmentDiffuseShSize}},
                                 {"linear_clamp", rhi::StaticSampler::LinearClamp}});
                            cmd.push_constants(pipeline, &push, sizeof(push));
                            cmd.dispatch(1, 1, 1);
                            environment.diffuse_written = true;
                        });
                    }});
}

void SkyEnvironmentFeature::add_prefilter_pass(rg::RenderGraph& graph, const Target& target,
                                               std::uint32_t level, std::uint32_t first_face,
                                               std::uint32_t face_count) {
    // The last pass of a step, and the steps done once it is recorded.
    const bool ends_step = level != 1
                               ? level == 0 || level + 1 == lighting::kEnvironmentSpecularMipCount
                               : face_count < rhi::kCubeFaceCount;
    const std::uint32_t done = level == 0   ? 1
                               : level == 1 ? 1 + (first_face + face_count) / kFacesPerStep
                                            : kSkyEnvironmentSteps;
    graph.add_pass(
        {.name = face_count == rhi::kCubeFaceCount
                     ? std::format("Sky specular {}", level)
                     : std::format("Sky specular {} faces {}", level, first_face),
         .kind = rg::PassKind::Compute,
         .images = {{.image = target.source, .usage = rg::Usage::ComputeRead},
                    // A later part of a level keeps the faces before it.
                    {.image = target.specular,
                     .usage =
                         first_face == 0 ? rg::Usage::ComputeWrite : rg::Usage::ComputeReadWrite,
                     .range = cube_level(level)}},
         .execute = [this, level, first_face, face_count, ends_step, done](rhi::CommandList& cmd) {
             record([&] {
                 PersistentImage& specular = environments_[building_].specular;
                 dispatch_prefilter(cmd, prefilter_pipeline_.get(), source_.handle(), kSourceFace,
                                    specular.handle(), level, first_face, face_count);
                 specular.written = true;
                 if (ends_step) {
                     steps_done_ = done;
                 }
             });
         }});
}

} // namespace aurore::scene_renderer
