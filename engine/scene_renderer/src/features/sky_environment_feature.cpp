#include "sky_environment_feature.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/gpu_layouts/atmosphere.hpp>
#include <aurore/gpu_layouts/clouds.hpp>
#include <aurore/gpu_layouts/environment.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/descriptor.hpp>

#include <exception>
#include <format>
#include <utility>
#include <vector>

#include "../environment_passes.hpp"

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

constexpr std::uint32_t kSourceFace = kSkyEnvironmentSourceFaceSize;
constexpr std::uint32_t kSourceMips = rhi::sampled_image_full_chain(kSourceFace, kSourceFace);
constexpr std::uint32_t kFacesPerStep = 2; // of level 1
// The longest fade under a clock: the light of a very long day comes in small steps far apart.
constexpr std::uint32_t kLongestFade = 120; // frames

// `count` mips of a cube from `mip` on, all six faces.
[[nodiscard]] constexpr rhi::ImageSubresourceRange cube_levels(std::uint32_t mip,
                                                               std::uint32_t count) noexcept {
    return {
        .base_mip = mip, .mip_count = count, .base_layer = 0, .layer_count = rhi::kCubeFaceCount};
}

[[nodiscard]] constexpr rhi::ImageSubresourceRange cube_level(std::uint32_t mip) noexcept {
    return cube_levels(mip, 1);
}

// The rows of the frame that wrote the sky view.
[[nodiscard]] gpu_layouts::SkyCubePushConstants
sky_cube_push(const lighting::AtmosphereParams& sky) noexcept {
    gpu_layouts::SkyCubePushConstants push{};
    push.face_size = kSourceFace;
    push.bottom_radius = sky.bottom_radius;
    push.source_count = (sky.flags & lighting::kAtmosphereFlagNight) != 0 ? 2 : 1;
    for (int c = 0; c < 3; ++c) {
        push.camera_position[c] = sky.camera_position[c];
        push.sun_direction[c] = sky.sun_direction[c];
        push.sun_illuminance[c] = sky.sun_illuminance[c] / sky.sun_lookup_scale;
        push.other_direction[c] = sky.other_direction[c];
        push.other_illuminance[c] = sky.other_illuminance[c] / sky.other_lookup_scale;
    }
    return push;
}

// A square image, or a cube with six layers, that compute passes write.
[[nodiscard]] PersistentImage create_cube_or_lookup(rhi::Device& device, std::uint32_t edge,
                                                    std::uint32_t mips, std::uint32_t layers,
                                                    rhi::ResourceState rest) {
    return {.image = {device, device.create_sampled_image(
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
    cloud_pipeline_ = create("cloud_sky_cube.comp", sizeof(gpu_layouts::CloudSkyCubePushConstants));
    downsample_pipeline_ =
        create("environment_cube_downsample.comp", sizeof(gpu_layouts::FaceSizePushConstants));
    prefilter_pipeline_ =
        create("environment_prefilter.comp", sizeof(gpu_layouts::PrefilterPushConstants));
    diffuse_pipeline_ = create("environment_diffuse_projection.comp",
                               sizeof(gpu_layouts::DiffuseProjectionPushConstants));
    fade_pipeline_ = create("sky_light_fade.comp", sizeof(gpu_layouts::SkyLightFadePushConstants));
}

bool SkyEnvironmentFeature::create_light(Environment& target) {
    if (!target.specular.handle().valid()) {
        target.specular = create_cube_or_lookup(
            device_, lighting::kEnvironmentSpecularFaceSize, lighting::kEnvironmentSpecularMipCount,
            rhi::kCubeFaceCount, rhi::ResourceState::ShaderReadOnly);
    }
    for (Coefficients* coefficients : {&target.diffuse, &target.clear_diffuse}) {
        const bool wanted = coefficients == &target.diffuse || target.clouds.has_value();
        if (wanted && !coefficients->buffer.get().valid()) {
            coefficients->buffer = {
                device_, device_.create_buffer({.size = lighting::kEnvironmentDiffuseShSize,
                                                .usage = rhi::BufferUsage::StorageBuffer,
                                                .memory = rhi::MemoryUsage::GpuOnly})};
            if (!coefficients->buffer.get().valid()) {
                return false;
            }
        }
    }
    return target.specular.handle().valid();
}

bool SkyEnvironmentFeature::create_resources(Environment& target) {
    try {
        if (!brdf_lookup_.handle().valid()) {
            brdf_lookup_ = create_cube_or_lookup(device_, lighting::kEnvironmentBrdfLookupSize, 1,
                                                 1, rhi::ResourceState::ShaderReadOnly);
        }
        if (brdf_lookup_.handle().valid() && !source_.handle().valid()) {
            source_ = create_cube_or_lookup(device_, kSourceFace, kSourceMips, rhi::kCubeFaceCount,
                                            rhi::ResourceState::ComputeShaderReadOnly);
        }
        if (!source_.handle().valid() || !create_light(target) ||
            (fades(target) && !create_light(shown_))) {
            AURORE_LOG_ERROR("SceneRenderer", "Sky environment images or buffers not created");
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
    rested_ = 0;
    if (build_failed_) {
        return false;
    }
    environments_[building_].complete = true;
    if (lit_ == building_) {
        if (std::exchange(logs_build_, false)) { // once, not for each hour a slider passes
            AURORE_LOG_INFO("SceneRenderer", "Sky environment built in one frame");
        }
        return false;
    }
    if (!fades(environments_[building_])) { // which would log it several times a second
        AURORE_LOG_DEBUG("SceneRenderer", "Sky environment rebuilt over {} frames",
                         kSkyEnvironmentSteps);
    }
    lit_ = building_;
    return true;
}

bool SkyEnvironmentFeature::build_wanted(const lighting::AtmosphereParams& sky,
                                         const std::optional<SkyClouds>& clouds,
                                         std::uint32_t rest) const noexcept {
    if (!attempted_.has_value() || !similar_sky_lighting(*attempted_, sky) ||
        attempted_clouds_.has_value() != clouds.has_value()) {
        return true;
    }
    if (!clouds.has_value()) {
        return false;
    }
    const bool changed = !attempted_clouds_->same_but_for_movement(*clouds);
    return (edited_ && changed) ||
           (rested_ >= rest && (changed || !attempted_clouds_->same_place(*clouds)));
}

EnvironmentRecord
SkyEnvironmentFeature::prepare(FrameView& frame,
                               const std::optional<lighting::AtmosphereParams>& sky_view,
                               const std::optional<SkyClouds>& clouds, bool edited) {
    FrameStats& stats = frame.stats;
    edited_ = edited_ || edited;
    steps_ = {};
    if (!build_active_) {
        ++rested_;
    }
    stats.sky_environment_rebuilt = finish_build(); // a first build was already shown
    if (build_active_ && steps_done_ == 0 && !clouds.has_value() &&
        environments_[building_].clouds.has_value()) {
        // The frame that was to draw the clouds never ran, and this one has none.
        build_active_ = false;
        attempted_.reset();
    }
    // The light of an hour that jumped, or of another scene, is built like the first one. The sky
    // view is the last frame's, so this frame is the first that can.
    const bool opened = std::exchange(opened_, edited);
    new_light_ = sky_view.has_value() && environments_[lit_].complete &&
                 ((last_view_.has_value() && sun_jumped(*last_view_, *sky_view)) ||
                  (opened && !similar_sky_lighting(environments_[lit_].sky, *sky_view)));
    if (new_light_) {
        build_active_ = false;
        attempted_.reset();
        environments_[lit_].complete = false;
    }
    last_view_ = sky_view;
    if (!build_active_ && sky_view.has_value() &&
        build_wanted(*sky_view, clouds, frame.quality.clouds.sky_light_rest)) {
        edited_ = false;
        attempted_ = *sky_view;
        attempted_clouds_ = clouds;
        building_ = environments_[lit_].complete ? lit_ ^ 1U : lit_;
        Environment& target = environments_[building_];
        target.complete = false;
        target.sky = *sky_view;
        target.clouds = clouds;
        steps_done_ = 0;
        interval_ = std::min(rested_ + kSkyEnvironmentSteps, kLongestFade);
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
    const bool faded = std::exchange(fades_, false);
    if (!lights_frame_) {
        return {};
    }
    fades_ = fades(environments_[lit_]);
    if (fades_ && (first_build || !faded || !shown_.complete)) {
        fade_left_ = 1; // from nothing, or from a sky without clouds: at once
    } else if (fades_ && stats.sky_environment_rebuilt) {
        // Until the next build ends, if it starts as soon as it may, or under a clock as long after
        // this one as this one after the last. A frame more there, since the wait for the turn of
        // the sun varies by one, and light that arrives early stands still for a frame.
        fade_left_ = has_clock(environments_[lit_])
                         ? interval_ + 1
                         : kSkyEnvironmentSteps + frame.quality.clouds.sky_light_rest;
    }
    return {.active = true,
            .cube = lit().specular.handle(),
            .mip_count = lighting::kEnvironmentSpecularMipCount,
            .brdf_lookup = brdf_lookup_.handle(),
            // The diffuse coefficients stay on the GPU: diffuse() replaces the record's zeros.
            .params = lighting::make_environment_params(lighting::DiffuseSh{},
                                                        lighting::kEnvironmentSpecularMipCount),
            .background = false};
}

bool SkyEnvironmentFeature::outdated(const lighting::AtmosphereParams& sky) const noexcept {
    return (attempted_.has_value() && !similar_sky_lighting(*attempted_, sky)) ||
           (environments_[lit_].complete && !similar_sky_lighting(environments_[lit_].sky, sky));
}

void SkyEnvironmentFeature::forget() noexcept {
    rebuild();
    for (Environment& environment : environments_) {
        environment.complete = false;
    }
    shown_.complete = false;
    last_view_.reset();
    logs_build_ = true;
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
                                       const FrameView& frame, const AtmosphereFeature& atmosphere,
                                       const CloudFeature& clouds) {
    const auto import_coefficients = [&](const char* name, const Coefficients& coefficients) {
        return graph.import_buffer(name, {.buffer = coefficients.buffer.get(),
                                          .initial_state = coefficients.written
                                                               ? rhi::ResourceState::ShaderReadOnly
                                                               : rhi::ResourceState::Undefined});
    };
    const auto import_environment = [&](const Environment& environment) {
        return Target{
            .specular = environment.specular.import_into(graph, "sky specular", rhi::kCubeFaceCount,
                                                         lighting::kEnvironmentSpecularMipCount),
            .diffuse = import_coefficients("sky diffuse", environment.diffuse),
            .clear_diffuse =
                environment.clouds.has_value()
                    ? import_coefficients("clear sky diffuse", environment.clear_diffuse)
                    : rg::GraphBufferHandle{}};
    };
    Target built;
    if (lights_frame_) {
        // Also in a frame that builds nothing: its fog reads the coefficients in a compute shader,
        // and the buffer has to rest where a later build's write waits for that.
        built = import_environment(environments_[lit_]);
        const Target shown = fades_ ? import_environment(shown_) : built;
        textures.environment_specular = shown.specular;
        textures.environment_diffuse = shown.diffuse;
        textures.clear_sky_diffuse = built.clear_diffuse;
        textures.environment_brdf = brdf_lookup_.import_into(graph, "environment BRDF");
    }
    if (steps_.first != steps_.end) {
        Target target = building_ == lit_ ? built : import_environment(environments_[building_]);
        target.source =
            source_.import_into(graph, "sky source cube", rhi::kCubeFaceCount, kSourceMips);
        add_build_passes(graph, textures, frame, target, atmosphere, clouds);
    }
    // A frame without a sky imports nothing to fade; the fade goes on when the sky is back.
    if (lights_frame_ && fades_ && fade_left_ > 0) {
        add_fade_pass(graph, textures, built);
    }
}

void SkyEnvironmentFeature::add_build_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                             const FrameView& frame, const Target& target,
                                             const AtmosphereFeature& atmosphere,
                                             const CloudFeature& clouds) {
    if (building_ == lit_ && !brdf_lookup_.written) {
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
        add_source_passes(graph, textures, frame, target, atmosphere, clouds);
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

void SkyEnvironmentFeature::add_fade_pass(rg::RenderGraph& graph, const FrameTextures& textures,
                                          const Target& built) {
    const bool replaces = fade_left_ == 1;
    const rg::Usage usage = replaces ? rg::Usage::ComputeWrite : rg::Usage::ComputeReadWrite;
    graph.add_pass(
        {.name = "Sky light fade",
         .kind = rg::PassKind::Compute,
         .images = {{.image = built.specular, .usage = rg::Usage::ComputeRead},
                    {.image = textures.environment_specular, .usage = usage}},
         .buffers = {{.buffer = built.diffuse, .usage = rg::Usage::ComputeRead},
                     {.buffer = textures.environment_diffuse, .usage = usage}},
         .execute = [this](rhi::CommandList& cmd) {
             if (build_failed_ && !environments_[lit_].complete) {
                 return; // the first build did not come about
             }
             const Environment& source = environments_[lit_];
             const rhi::PipelineHandle pipeline = fade_pipeline_.get();
             try {
                 cmd.bind_pipeline(pipeline);
                 for (std::uint32_t level = 0; level < lighting::kEnvironmentSpecularMipCount;
                      ++level) {
                     cmd.bind_group(
                         pipeline, "pass",
                         {{"built", rhi::SampledTextureView{.image = source.specular.handle(),
                                                            .base_mip = level}},
                          {"built_diffuse",
                           rhi::BufferRange{.buffer = source.diffuse.buffer.get(),
                                            .size = lighting::kEnvironmentDiffuseShSize}},
                          {"shown", rhi::StorageTextureView{.image = shown_.specular.handle(),
                                                            .mip = level}},
                          {"shown_diffuse",
                           rhi::BufferRange{.buffer = shown_.diffuse.buffer.get(),
                                            .size = lighting::kEnvironmentDiffuseShSize}}});
                     const std::uint32_t face = lighting::kEnvironmentSpecularFaceSize >> level;
                     const gpu_layouts::SkyLightFadePushConstants push{
                         .face_size = face,
                         .level = level,
                         .amount = 1.0F / static_cast<float>(fade_left_)};
                     cmd.push_constants(pipeline, &push, sizeof(push));
                     // The first dispatch also covers the nine coefficients.
                     cmd.dispatch(environment_groups(face), environment_groups(face),
                                  rhi::kCubeFaceCount);
                 }
             } catch (const std::exception& error) {
                 AURORE_LOG_ERROR("SceneRenderer", "Sky light fade not recorded: {}", error.what());
                 return;
             }
             shown_.specular.written = true;
             shown_.diffuse.written = true;
             shown_.complete = true;
             --fade_left_;
         }});
}

void SkyEnvironmentFeature::add_source_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                              const FrameView& frame, const Target& target,
                                              const AtmosphereFeature& atmosphere,
                                              const CloudFeature& clouds) {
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
                            const gpu_layouts::SkyCubePushConstants push = sky_cube_push(sky);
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
    if (environments_[building_].clouds.has_value()) {
        // The clear sky is smooth: a quarter of the texels of mip 0 are enough.
        add_diffuse_pass(graph, "Clear sky diffuse", target, target.clear_diffuse,
                         &Environment::clear_diffuse, 0);
        add_cloud_pass(graph, textures, frame, target, atmosphere, clouds);
    }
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
    add_diffuse_pass(graph, "Sky diffuse", target, target.diffuse, &Environment::diffuse,
                     kSkyEnvironmentDiffuseMip);
}

void SkyEnvironmentFeature::add_diffuse_pass(rg::RenderGraph& graph, const char* name,
                                             const Target& target,
                                             rg::GraphBufferHandle destination,
                                             Coefficients Environment::* coefficients,
                                             std::uint32_t mip) {
    graph.add_pass(
        {.name = name,
         .kind = rg::PassKind::Compute,
         .images = {{.image = target.source,
                     .usage = rg::Usage::ComputeRead,
                     .range = cube_levels(0, mip + 1)}},
         .buffers = {{.buffer = destination, .usage = rg::Usage::ComputeWrite}},
         .execute = [this, coefficients, mip](rhi::CommandList& cmd) {
             record([&] {
                 Coefficients& written = environments_[building_].*coefficients;
                 const gpu_layouts::DiffuseProjectionPushConstants push{
                     .face_size = kSkyEnvironmentDiffuseFaceSize, .lod = static_cast<float>(mip)};
                 const rhi::PipelineHandle pipeline = diffuse_pipeline_.get();
                 cmd.bind_pipeline(pipeline);
                 cmd.bind_group(pipeline, "pass",
                                {{"source", rhi::SampledTextureView{.image = source_.handle(),
                                                                    .mip_count = mip + 1}},
                                 {"coefficients",
                                  rhi::BufferRange{.buffer = written.buffer.get(),
                                                   .size = lighting::kEnvironmentDiffuseShSize}},
                                 {"linear_clamp", rhi::StaticSampler::LinearClamp}});
                 cmd.push_constants(pipeline, &push, sizeof(push));
                 cmd.dispatch(1, 1, 1);
                 written.written = true;
             });
         }});
}

void SkyEnvironmentFeature::add_cloud_pass(rg::RenderGraph& graph, FrameTextures& textures,
                                           const FrameView& frame, const Target& target,
                                           const AtmosphereFeature& atmosphere,
                                           const CloudFeature& clouds) {
    atmosphere.import_transmittance(graph, textures);
    clouds.import_images(graph, textures);
    rg::PassDesc pass{
        .name = "Sky cube clouds",
        .kind = rg::PassKind::Compute,
        .images = {{.image = textures.cloud_map, .usage = rg::Usage::ComputeRead},
                   {.image = textures.cloud_shape, .usage = rg::Usage::ComputeRead},
                   {.image = textures.cloud_detail, .usage = rg::Usage::ComputeRead},
                   {.image = textures.transmittance, .usage = rg::Usage::ComputeRead},
                   {.image = target.source,
                    .usage = rg::Usage::ComputeReadWrite,
                    .range = cube_level(0)}},
        .buffers = {{.buffer = target.clear_diffuse, .usage = rg::Usage::ComputeRead}},
        .execute = [this, &frame, &clouds](rhi::CommandList& cmd) {
            record([&] {
                const Environment& environment = environments_[building_];
                std::vector<rhi::BindGroupResource> values = clouds.resources(frame);
                values.push_back(clouds.thin_resource(frame));
                values.insert(values.end(),
                              {{"clear_diffuse",
                                rhi::BufferRange{.buffer = environment.clear_diffuse.buffer.get(),
                                                 .size = lighting::kEnvironmentDiffuseShSize}},
                               {"cube", rhi::StorageTextureView{.image = source_.handle()}}});
                const rhi::PipelineHandle pipeline = cloud_pipeline_.get();
                cmd.bind_pipeline(pipeline);
                cmd.bind_group(pipeline, "frame", frame.frame_block);
                cmd.bind_group(pipeline, "pass", values);
                const glm::vec3& camera = environment.clouds->camera_position;
                const gpu_layouts::CloudSkyCubePushConstants push{
                    .camera_position = {camera.x, camera.y, camera.z}, .face_size = kSourceFace};
                cmd.push_constants(pipeline, &push, sizeof(push));
                cmd.dispatch(environment_groups(kSourceFace), environment_groups(kSourceFace),
                             rhi::kCubeFaceCount);
            });
        }};
    if (environments_[building_].clouds->params.thin_coverage > 0.0F) {
        pass.images.push_back({.image = textures.cloud_thin, .usage = rg::Usage::ComputeRead});
    }
    if (frame.cloud_shadows) {
        pass.images.push_back({.image = textures.cloud_shadow, .usage = rg::Usage::ComputeRead});
    }
    graph.add_pass(std::move(pass));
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
