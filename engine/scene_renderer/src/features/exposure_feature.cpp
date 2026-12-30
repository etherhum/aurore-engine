#include "exposure_feature.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/gpu_layouts/frame.hpp>
#include <aurore/lighting/fog.hpp>
#include <aurore/rhi/bind_group.hpp>

#include <cmath>
#include <exception>
#include <glm/geometric.hpp>
#include <utility>

#include "cloud_feature.hpp"

namespace aurore::scene_renderer {

namespace rg = render_graph;

namespace {

// After a cut the light of the sky, the fog and the clouds take some frames to appear.
constexpr std::uint32_t kOpeningFrames = 6;
// In the first of them the exposure may be so far off that the histories hold nothing useful.
constexpr std::uint32_t kLostFrames = 3;
constexpr std::uint32_t kGroupEdge = 8 * gpu_layouts::kExposurePixelStep; // pixels
constexpr std::size_t kHistogramBytes = gpu_layouts::kExposureBins * sizeof(std::uint32_t);

} // namespace

ExposureFeature::ExposureFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders,
                                 bool enabled)
    : device_(device) {
    if (!enabled) {
        return;
    }
    histogram_pipeline_ = {device,
                           device.create_compute_pipeline(
                               {.compute_shader = shaders.load("exposure_histogram.comp"),
                                .push_constant_size = sizeof(gpu_layouts::PostPushConstants)})};
    adapt_pipeline_ = {device, device.create_compute_pipeline(
                                   {.compute_shader = shaders.load("exposure_adapt.comp")})};
}

bool ExposureFeature::ensure_buffers() {
    if (failed_ || buffers_[1].get().valid()) {
        return !failed_;
    }
    try {
        for (OwnedBuffer& buffer : buffers_) {
            buffer = {device_, device_.create_buffer({.size = sizeof(ExposureState),
                                                      .usage = rhi::BufferUsage::StorageBuffer,
                                                      .memory = rhi::MemoryUsage::GpuOnly})};
        }
        failed_ = !buffers_[0].get().valid() || !buffers_[1].get().valid();
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Exposure buffers: {}", error.what());
        failed_ = true;
    }
    if (failed_) {
        AURORE_LOG_ERROR("SceneRenderer", "The exposure cannot adapt and stays as authored");
    }
    return !failed_;
}

void ExposureFeature::prepare(FrameView& frame, const FrameInput& input,
                              const std::optional<lighting::AtmosphereParams>& sky,
                              bool new_light) {
    const bool followed = std::exchange(recorded_, false);
    if (followed) {
        current_ ^= 1U;
        measured_ = true;
    }
    authored_ = {.ev100_offset = ev100_offset(input.ev100)};
    frame.next_exposure = {};
    const double now = std::isfinite(input.time_seconds) ? input.time_seconds : 0.0;
    const double before = std::exchange(time_, now);
    frame.exposure_adapts = input.adaptive_exposure.has_value() && input.upload_environment &&
                            frame.width > 0 && frame.height > 0 && adapt_pipeline_.get().valid() &&
                            ensure_buffers();
    frame.stats.exposure_adapts = frame.exposure_adapts;
    if (!frame.exposure_adapts) {
        measured_ = false;
        camera_.reset();
        sky_.reset();
        return;
    }
    const std::optional<core::Vec3> last = std::exchange(camera_, frame.camera.position);
    const std::optional<lighting::AtmosphereParams> last_sky = std::exchange(sky_, sky);
    if (input.reset_fog_history || !last.has_value() ||
        !(glm::distance(*last, frame.camera.position) <= lighting::kFogHistoryCutDistance) ||
        (last_sky.has_value() && sky.has_value() && sun_jumped(*last_sky, *sky))) {
        opening_ = kOpeningFrames;
        measured_ = false;
        const LightSet& lights = frame.lights;
        authored_.ev100_offset = ev100_offset(
            lights.has_sun ? opening_ev100(*input.adaptive_exposure, lights.lights[0].intensity)
                           : input.ev100);
    } else if (new_light) {
        // The light of the sky follows a jump one frame later.
        opening_ = kOpeningFrames;
    }
    // A frame that measured nothing, such as one of a debug view, leaves the same exposure for this
    // one, whose change then is not that of the frame before.
    if (opening_ > kOpeningFrames - kLostFrames || (measured_ && !followed)) {
        frame.stats.fog_history_used = false;
        CloudFeature::drop_history(frame);
    }
    params_ = make_exposure_params(*input.adaptive_exposure, now - before, opening_ > 0);
    if (opening_ > 0) {
        --opening_;
    }
}

void ExposureFeature::import_current(rg::RenderGraph& graph, FrameTextures& textures) const {
    if (current().valid()) {
        textures.exposure = graph.import_buffer(
            "exposure", {.buffer = current(), .initial_state = rhi::ResourceState::ShaderReadOnly});
    }
}

void ExposureFeature::add_passes(rg::RenderGraph& graph, FrameTextures& textures,
                                 FrameView& frame) {
    if (!frame.exposure_adapts || frame.heatmap || !frame.view.prepasses) {
        return;
    }
    counted_ = false;
    const rg::GraphBufferHandle histogram =
        graph.create_buffer("exposure histogram", {.size = kHistogramBytes});
    // Its last readers were the passes of the frame before.
    textures.next_exposure =
        graph.import_buffer("next exposure", {.buffer = buffers_.at(current_ ^ 1U).get(),
                                              .initial_state = rhi::ResourceState::ShaderReadOnly});
    graph.add_pass({.name = "Exposure clear",
                    .kind = rg::PassKind::Copy,
                    .buffers = {{.buffer = histogram, .usage = rg::Usage::TransferDst}},
                    .execute = [&graph, histogram](rhi::CommandList& cmd) {
                        cmd.fill_buffer(
                            {.buffer = graph.buffer(histogram), .size = kHistogramBytes}, 0);
                    }});
    rg::PassDesc measuring{
        .name = "Exposure histogram",
        .kind = rg::PassKind::Compute,
        .buffers = {{.buffer = histogram, .usage = rg::Usage::ComputeReadWrite}},
        .execute = [this, &graph, &frame, histogram, textures](rhi::CommandList& cmd) {
            record_histogram(cmd, frame, frame_images(graph, textures, frame),
                             graph.buffer(histogram));
        }};
    read_frame_images(measuring, textures, rg::Usage::ComputeRead);
    graph.add_pass(std::move(measuring));
    rg::PassDesc adapting{
        .name = "Exposure",
        .kind = rg::PassKind::Compute,
        .buffers = {{.buffer = histogram, .usage = rg::Usage::ComputeRead},
                    {.buffer = textures.next_exposure, .usage = rg::Usage::ComputeWrite}},
        .execute = [this, &graph, &frame, histogram](rhi::CommandList& cmd) {
            record_adaptation(cmd, frame, graph.buffer(histogram));
        }};
    if (textures.exposure.valid()) {
        adapting.buffers.push_back({.buffer = textures.exposure, .usage = rg::Usage::ComputeRead});
    }
    graph.add_pass(std::move(adapting));
}

void ExposureFeature::record_histogram(rhi::CommandList& cmd, const FrameView& frame,
                                       const FrameImages& images, rhi::BufferHandle histogram) {
    const rhi::PipelineHandle pipeline = histogram_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "frame", frame.frame_block);
        std::vector<rhi::BindGroupResource> values = frame_image_values(images);
        values.insert(values.end(), {{"params", frame.exposure_params},
                                     {"histogram", rhi::BufferRange{.buffer = histogram}}});
        cmd.bind_group(pipeline, "pass", values);
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Exposure histogram not recorded: {}", error.what());
        return;
    }
    const gpu_layouts::PostPushConstants push = post_push_constants(frame, images);
    cmd.push_constants(pipeline, &push, sizeof(push));
    cmd.dispatch(group_count(frame.width, kGroupEdge), group_count(frame.height, kGroupEdge), 1);
    counted_ = true;
}

void ExposureFeature::record_adaptation(rhi::CommandList& cmd, FrameView& frame,
                                        rhi::BufferHandle histogram) {
    if (!counted_) {
        return;
    }
    const rhi::BufferRange next{.buffer = buffers_.at(current_ ^ 1U).get()};
    const rhi::PipelineHandle pipeline = adapt_pipeline_.get();
    try {
        cmd.bind_pipeline(pipeline);
        cmd.bind_group(pipeline, "pass",
                       {{"params", frame.exposure_params},
                        {"histogram", rhi::BufferRange{.buffer = histogram}},
                        {"exposure", frame.exposure},
                        {"next_exposure", next}});
    } catch (const std::exception& error) {
        AURORE_LOG_ERROR("SceneRenderer", "Exposure pass not recorded: {}", error.what());
        return;
    }
    cmd.dispatch(1, 1, 1);
    frame.next_exposure = next;
    recorded_ = true;
}

} // namespace aurore::scene_renderer
