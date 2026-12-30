#pragma once

#include <aurore/gpu_layouts/frame.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/bind_group.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <vector>

#include "frame_view.hpp"
#include "owned.hpp"

namespace aurore::scene_renderer {

// What shaders/compose.slang makes a pixel of: the post pass shows it, and ExposureFeature measures
// it.
struct FrameImages {
    rhi::ImageHandle color;
    rhi::ImageHandle depth;
    rhi::ImageHandle cloud_color; // black without clouds, as the next
    rhi::ImageHandle cloud_distance;
    rhi::ImageHandle particles; // black without particles
    bool has_particles = false;
};
[[nodiscard]] FrameImages frame_images(const render_graph::RenderGraph& graph,
                                       const FrameTextures& textures, const FrameView& frame);
// Their fields in the `pass` block.
[[nodiscard]] std::vector<rhi::BindGroupResource> frame_image_values(const FrameImages& images);
// Adds them, and all else that the composition reads, to what `pass` uses.
void read_frame_images(render_graph::PassDesc& pass, const FrameTextures& textures,
                       render_graph::Usage usage);
[[nodiscard]] gpu_layouts::PostPushConstants
post_push_constants(const FrameView& frame, const FrameImages& images) noexcept;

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
    void draw(rhi::CommandList& cmd, const FrameView& frame, const FrameImages& images) const;

    OwnedPipeline pipeline_;
};

} // namespace aurore::scene_renderer
