#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>

#include <array>
#include <functional>

#include "frame_view.hpp"
#include "mesh_pipelines.hpp"
#include "owned.hpp"

namespace aurore::scene_renderer {

// The scene pass: the background and the lit meshes, into the HDR and depth targets it creates and
// the view's entity ids.
class SceneOpaqueFeature {
public:
    // Draws other surfaces, inside the pass.
    using DrawSurfaces = std::function<void(rhi::CommandList&)>;

    SceneOpaqueFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool entity_ids,
                       bool background);

    // `other_surfaces` are drawn after the background and before the meshes, which a large
    // occluder such as the terrain may hide.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                    const FrameView& frame, DrawSurfaces other_surfaces) const;

    // Whether it can draw a background (SceneRendererDesc::environment_background).
    [[nodiscard]] bool has_background() const noexcept {
        return background_pipeline_.get().valid();
    }

private:
    void draw_background(rhi::CommandList& cmd, const FrameView& frame) const;
    void draw_meshes(rhi::CommandList& cmd, const FrameView& frame) const;

    bool entity_ids_;
    // [lit variant][mode]: winding x double-sided x alpha-masked (0038:T001).
    std::array<std::array<OwnedPipeline, kLitModes.size()>, kLitVariantCount> lit_pipelines_;
    OwnedPipeline background_pipeline_;
};

} // namespace aurore::scene_renderer
