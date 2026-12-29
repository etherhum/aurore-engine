#include "atmosphere_feature.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/gpu_layouts/atmosphere.hpp>

#include <cstring>
#include <exception>
#include <glm/gtc/type_ptr.hpp>
#include <stdexcept>
#include <string_view>

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

constexpr std::uint32_t kSkyViewLayers = 2; // atmosphere_source of atmosphere_common.slang

// numthreads(8, 8, 1) of every pass
[[nodiscard]] std::uint32_t groups(std::uint32_t edge) noexcept {
    return group_count(edge, 8);
}

} // namespace

AtmosphereFeature::AtmosphereFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders,
                                     bool enabled)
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
    transmittance_pipeline_ =
        create("atmosphere_transmittance.comp", sizeof(gpu_layouts::TransmittancePushConstants));
    multi_scattering_pipeline_ = create("atmosphere_multi_scattering.comp",
                                        sizeof(gpu_layouts::MultiScatteringPushConstants));
    sky_view_pipeline_ =
        create("atmosphere_sky_view.comp", sizeof(gpu_layouts::SkyViewPushConstants));
    aerial_perspective_pipeline_ = create("atmosphere_aerial_perspective.comp",
                                          sizeof(gpu_layouts::AerialPerspectivePushConstants));
}

PersistentImage AtmosphereFeature::create_image(std::uint32_t width, std::uint32_t height,
                                                std::uint32_t depth, std::uint32_t layers) const {
    return {.image = {device_, device_.create_sampled_image(
                                   {.width = width,
                                    .height = height,
                                    .array_layers = layers,
                                    .usage = rhi::ImageUsage::Sampled | rhi::ImageUsage::Storage,
                                    .depth = depth},
                                   {})},
            .storage = true};
}

PersistentImage AtmosphereFeature::create_sky_view(const SkyQuality& quality) const {
    if (!sky_view().valid()) {
        return {};
    }
    PersistentImage created =
        create_image(quality.view_width, quality.view_height, 1, kSkyViewLayers);
    if (!created.handle().valid()) {
        throw std::runtime_error("the device cannot create the sky view");
    }
    return created;
}

bool AtmosphereFeature::usable(const lighting::AtmosphereSettings* settings,
                               const SkyQuality& quality) {
    if (settings == nullptr || !transmittance_pipeline_.get().valid() ||
        lighting::atmosphere_settings_error(*settings) != nullptr) {
        return false;
    }
    const auto ensure = [this](PersistentImage& target, std::uint32_t width, std::uint32_t height,
                               std::uint32_t depth = 1, std::uint32_t layers = 1) {
        if (!target.handle().valid()) {
            target = create_image(width, height, depth, layers);
        }
        return target.handle().valid();
    };
    constexpr std::uint32_t kVolumeEdge = lighting::kAtmosphereAerialPerspectiveSize;
    const bool lookups = ensure(transmittance_, lighting::kAtmosphereTransmittanceWidth,
                                lighting::kAtmosphereTransmittanceHeight) &&
                         ensure(multi_scattering_, lighting::kAtmosphereMultiScatteringSize,
                                lighting::kAtmosphereMultiScatteringSize);
    return lookups &&
           ensure(sky_view_, quality.view_width, quality.view_height, 1, kSkyViewLayers) &&
           ensure(aerial_perspective_, kVolumeEdge, kVolumeEdge, kVolumeEdge);
}

lighting::AtmosphereParams
AtmosphereFeature::prepare(FrameView& frame, const std::optional<lighting::AtmosphereParams>& sky) {
    frame.stats.atmosphere_active = sky.has_value();
    frame.stats.atmosphere_rebuild = false;
    frame.stats.aerial_perspective_active = false;
    if (!sky.has_value()) {
        // The lookups are kept for a later frame with the same medium.
        return {};
    }
    sky_ = *sky;
    if (!lighting::same_atmosphere_medium(sky_, medium_)) {
        transmittance_built_ = false;
        lookups_built_ = false;
    }
    medium_ = sky_;
    frame.stats.atmosphere_rebuild = !lookups_built_;
    // The post pass applies the volume only once a frame has written it; before that the frame
    // block names the black one.
    frame.stats.aerial_perspective_active = aerial_perspective_.written;
    lighting::AtmosphereParams record = sky_;
    if (aerial_perspective_.written) {
        record.flags |= lighting::kAtmosphereFlagAerialPerspective;
    }
    return record;
}

void AtmosphereFeature::import_sky_view(rg::RenderGraph& graph, FrameTextures& textures) const {
    if (!textures.sky_view.valid()) {
        textures.sky_view = sky_view_.import_into(graph, "sky view", kSkyViewLayers);
    }
}

void AtmosphereFeature::import_transmittance(rg::RenderGraph& graph,
                                             FrameTextures& textures) const {
    if (!textures.transmittance.valid()) {
        textures.transmittance = transmittance_.import_into(graph, "transmittance");
    }
}

void AtmosphereFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                   FrameView& frame) {
    if (!frame.stats.atmosphere_active) {
        return;
    }
    import_transmittance(graph, textures);
    textures.multi_scattering = multi_scattering_.import_into(graph, "multiple scattering");
    import_sky_view(graph, textures);
    textures.aerial_perspective = aerial_perspective_.import_into(graph, "aerial perspective");
    const rg::ImageAccess transmittance{.image = textures.transmittance,
                                        .usage = rg::Usage::ComputeRead};
    const rg::ImageAccess multi_scattering{.image = textures.multi_scattering,
                                           .usage = rg::Usage::ComputeRead};
    if (!lookups_built_) {
        graph.add_pass(
            {.name = "Transmittance",
             .kind = rg::PassKind::Compute,
             .images = {{.image = textures.transmittance, .usage = rg::Usage::ComputeWrite}},
             .execute = [this, &frame](rhi::CommandList& cmd) {
                 record_transmittance(cmd, frame);
             }});
        graph.add_pass(
            {.name = "Multiple scattering",
             .kind = rg::PassKind::Compute,
             .images = {transmittance,
                        {.image = textures.multi_scattering, .usage = rg::Usage::ComputeWrite}},
             .execute = [this, &frame](rhi::CommandList& cmd) {
                 record_multi_scattering(cmd, frame);
             }});
    }
    graph.add_pass(
        {.name = "Sky view",
         .kind = rg::PassKind::AsyncCompute,
         .images = {transmittance,
                    multi_scattering,
                    {.image = textures.sky_view, .usage = rg::Usage::ComputeWrite}},
         .execute = [this, &frame](rhi::CommandList& cmd) { record_sky_view(cmd, frame); }});
    graph.add_pass(
        {.name = "Aerial perspective",
         .kind = rg::PassKind::AsyncCompute,
         .images = {transmittance,
                    multi_scattering,
                    {.image = textures.aerial_perspective, .usage = rg::Usage::ComputeWrite}},
         .execute = [this, &frame](rhi::CommandList& cmd) {
             record_aerial_perspective(cmd, frame);
         }});
}

void AtmosphereFeature::record_transmittance(rhi::CommandList& cmd, const FrameView& frame) {
    const rhi::PipelineHandle pipeline = transmittance_pipeline_.get();
    transmittance_built_ = false;
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"atmosphere", frame.atmosphere_record},
                        {"destination", rhi::StorageTextureView{.image = transmittance()}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere transmittance pass not recorded: {}",
                         error.what());
        return;
    }
    const gpu_layouts::TransmittancePushConstants push{
        .width = lighting::kAtmosphereTransmittanceWidth,
        .height = lighting::kAtmosphereTransmittanceHeight,
        .steps = lighting::kAtmosphereTransmittanceSteps};
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(groups(lighting::kAtmosphereTransmittanceWidth),
                 groups(lighting::kAtmosphereTransmittanceHeight), 1);
    transmittance_.written = true;
    transmittance_built_ = true;
}

void AtmosphereFeature::record_multi_scattering(rhi::CommandList& cmd, const FrameView& frame) {
    if (!transmittance_built_) {
        return;
    }
    const rhi::PipelineHandle pipeline = multi_scattering_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"atmosphere", frame.atmosphere_record},
                        {"transmittance", rhi::SampledTextureView{.image = transmittance()}},
                        {"destination", rhi::StorageTextureView{.image = multi_scattering()}},
                        {"linear_clamp", rhi::StaticSampler::LinearClamp}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere multiple-scattering pass not recorded: {}",
                         error.what());
        return;
    }
    const gpu_layouts::MultiScatteringPushConstants push{
        .size = lighting::kAtmosphereMultiScatteringSize,
        .directions = lighting::kAtmosphereMultiScatteringDirections,
        .steps = lighting::kAtmosphereMultiScatteringSteps,
        .transmittance_width = static_cast<float>(lighting::kAtmosphereTransmittanceWidth),
        .transmittance_height = static_cast<float>(lighting::kAtmosphereTransmittanceHeight)};
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(groups(lighting::kAtmosphereMultiScatteringSize),
                 groups(lighting::kAtmosphereMultiScatteringSize), 1);
    multi_scattering_.written = true;
    lookups_built_ = true;
}

void AtmosphereFeature::record_sky_view(rhi::CommandList& cmd, FrameView& frame) {
    if (!lookups_built_) {
        return;
    }
    const rhi::PipelineHandle pipeline = sky_view_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"atmosphere", frame.atmosphere_record},
                        {"transmittance", rhi::SampledTextureView{.image = transmittance()}},
                        {"multi_scattering", rhi::SampledTextureView{.image = multi_scattering()}},
                        {"linear_clamp", rhi::StaticSampler::LinearClamp},
                        {"destination", rhi::StorageTextureView{.image = sky_view()}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere sky-view pass not recorded: {}",
                         error.what());
        return; // the previous sky view, if any, stays
    }
    const SkyQuality& quality = frame.quality.sky;
    const gpu_layouts::SkyViewPushConstants push{
        .width = quality.view_width,
        .height = quality.view_height,
        .steps = quality.view_steps,
        .transmittance_width = static_cast<float>(lighting::kAtmosphereTransmittanceWidth),
        .transmittance_height = static_cast<float>(lighting::kAtmosphereTransmittanceHeight),
        .multi_scattering_size = static_cast<float>(lighting::kAtmosphereMultiScatteringSize)};
    cmd.push_constants(pipeline, &push, sizeof(push));
    const std::uint32_t sources = (sky_.flags & lighting::kAtmosphereFlagNight) != 0 ? 2 : 1;
    cmd.dispatch(groups(quality.view_width), groups(quality.view_height), sources);
    sky_view_.written = true;
    sky_view_params_ = sky_;
    frame.sky_view_written = true;
}

void AtmosphereFeature::record_aerial_perspective(rhi::CommandList& cmd, const FrameView& frame) {
    if (!lookups_built_) {
        return;
    }
    const rhi::PipelineHandle pipeline = aerial_perspective_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"atmosphere", frame.atmosphere_record},
                        {"transmittance", rhi::SampledTextureView{.image = transmittance()}},
                        {"multi_scattering", rhi::SampledTextureView{.image = multi_scattering()}},
                        {"linear_clamp", rhi::StaticSampler::LinearClamp},
                        {"destination", rhi::StorageTextureView{.image = aerial_perspective()}}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Atmosphere aerial-perspective pass not recorded: {}",
                         error.what());
        return; // the previous volume, if any, stays
    }
    const BackgroundBasis basis = background_basis(frame.camera);
    gpu_layouts::AerialPerspectivePushConstants push{};
    std::memcpy(push.forward, glm::value_ptr(basis.forward), sizeof(push.forward));
    std::memcpy(push.right_scaled, glm::value_ptr(basis.right_scaled), sizeof(push.right_scaled));
    std::memcpy(push.up_scaled, glm::value_ptr(basis.up_scaled), sizeof(push.up_scaled));
    push.transmittance_width = static_cast<float>(lighting::kAtmosphereTransmittanceWidth);
    push.transmittance_height = static_cast<float>(lighting::kAtmosphereTransmittanceHeight);
    push.multi_scattering_size = static_cast<float>(lighting::kAtmosphereMultiScatteringSize);
    push.size = lighting::kAtmosphereAerialPerspectiveSize;
    push.steps_per_slice = lighting::kAtmosphereAerialPerspectiveStepsPerSlice;
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(groups(lighting::kAtmosphereAerialPerspectiveSize),
                 groups(lighting::kAtmosphereAerialPerspectiveSize), 1);
    aerial_perspective_.written = true;
}

} // namespace aurore::scene_renderer
