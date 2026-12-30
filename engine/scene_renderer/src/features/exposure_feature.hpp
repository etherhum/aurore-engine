#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/exposure_logic.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <array>
#include <cstdint>
#include <optional>

#include "frame_view.hpp"
#include "owned.hpp"
#include "post_feature.hpp"

namespace aurore::scene_renderer {

// The exposure that follows the brightness of the image (ADR-0059 Decision 5). Two compute passes
// before the post pass measure what it is about to show and write the exposure of the next frame,
// which stays on the GPU. The post pass brings its own image to that exposure too, so a scene that
// opens in the wrong one does not flash. The fog and the clouds multiply what they keep of the
// frame before by ExposureState::change.
//
// It goes to its target at once in the first frames after a cut: a scene that opens, Play, Stop, an
// hour that jumps or a camera that does.
class ExposureFeature {
public:
    // Not `enabled` (a preview renderer): every frame has the exposure it asks for.
    ExposureFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled);

    // After the light of the sky, which has another hour's at once with `new_light`. `sky` is this
    // frame's, if it has one. Sets FrameView::exposure_adapts and
    // drops the histories of fog and clouds that this frame's exposure cannot be brought to.
    void prepare(FrameView& frame, const FrameInput& input,
                 const std::optional<lighting::AtmosphereParams>& sky, bool new_light);
    // The frame's own exposure, for a frame that has none from the GPU: a fixed one, or the first
    // after a cut.
    [[nodiscard]] const ExposureState& authored() const noexcept {
        return authored_;
    }
    [[nodiscard]] const ExposureParams& params() const noexcept {
        return params_;
    }
    // What the frame before wrote for this one, or an invalid handle: authored() then.
    [[nodiscard]] rhi::BufferHandle current() const noexcept {
        return measured_ ? buffers_.at(current_).get() : rhi::BufferHandle{};
    }

    // Hands current() to the frame's passes: before all of them.
    void import_current(render_graph::RenderGraph& graph, FrameTextures& textures) const;
    // The measuring, right before the post pass.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures, FrameView& frame);

private:
    [[nodiscard]] bool ensure_buffers();
    void record_histogram(rhi::CommandList& cmd, const FrameView& frame, const FrameImages& images,
                          rhi::BufferHandle histogram);
    void record_adaptation(rhi::CommandList& cmd, FrameView& frame, rhi::BufferHandle histogram);

    rhi::Device& device_;
    OwnedPipeline histogram_pipeline_; // both invalid when not enabled
    OwnedPipeline adapt_pipeline_;
    std::array<OwnedBuffer, 2> buffers_; // one ExposureState each: this frame's and the next one's
    std::size_t current_ = 0;
    bool measured_ = false; // buffers_[current_] holds this frame's exposure
    bool failed_ = false;   // no buffers: reported once, not retried
    bool counted_ = false;  // this frame's histogram was recorded
    bool recorded_ = false; // the last frame wrote the other buffer
    ExposureState authored_{};
    ExposureParams params_{};
    std::uint32_t opening_ = 0; // frames that still go to their target at once
    double time_ = 0.0;
    // The last adapting frame's.
    std::optional<core::Vec3> camera_;
    std::optional<lighting::AtmosphereParams> sky_;
};

} // namespace aurore::scene_renderer
