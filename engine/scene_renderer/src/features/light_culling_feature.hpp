#pragma once

#include <aurore/lighting/light_culling.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include "frame_view.hpp"
#include "owned.hpp"

namespace aurore::scene_renderer {

// The camera that this frame's clusters follow.
[[nodiscard]] lighting::ClusterView cluster_view(const FrameView& frame) noexcept;

// The clustered light culling and its buffers. They are written and read in GPU order, so one pair
// serves every frame.
class LightCullingFeature {
public:
    // Not `enabled`: no frame culls, and the clusters stay empty, so no point light or spot
    // reaches a draw.
    LightCullingFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled);

    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                    const FrameView& frame) const;

    [[nodiscard]] bool enabled() const noexcept {
        return pipeline_.get().valid();
    }
    [[nodiscard]] rhi::BufferHandle cluster_ranges() const noexcept {
        return cluster_ranges_.get();
    }
    [[nodiscard]] rhi::BufferHandle light_indices() const noexcept {
        return light_indices_.get();
    }

private:
    void dispatch(rhi::CommandList& cmd, const FrameView& frame) const;

    OwnedBuffer cluster_ranges_;
    OwnedBuffer light_indices_;
    OwnedPipeline pipeline_; // invalid when not enabled
};

} // namespace aurore::scene_renderer
