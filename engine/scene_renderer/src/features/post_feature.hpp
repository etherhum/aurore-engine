#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include "frame_view.hpp"
#include "owned.hpp"

namespace aurore::scene_renderer {

// The post pass (ADR-0034 section 2): a full-screen triangle that reads the scene pass's targets,
// resolves the clouds, the fog, the aerial perspective, the particles and ACES for scene radiance
// and passes display-referred pixels through behind the particles, into the view's output.
class PostFeature {
public:
    PostFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders,
                rhi::Format output_format);

    void add_passes(render_graph::RenderGraph& graph, const FrameTextures& textures,
                    const FrameView& frame) const;

private:
    struct Images {
        rhi::ImageHandle color;
        rhi::ImageHandle depth;
        rhi::ImageHandle cloud_color; // black without clouds, as the next
        rhi::ImageHandle cloud_distance;
        rhi::ImageHandle particles; // invalid without particles
    };
    void draw(rhi::CommandList& cmd, const FrameView& frame, const Images& images) const;

    OwnedPipeline pipeline_;
};

} // namespace aurore::scene_renderer
