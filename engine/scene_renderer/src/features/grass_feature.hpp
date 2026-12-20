#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/grass_logic.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <array>
#include <cstdint>
#include <string>

#include "frame_view.hpp"
#include "generated_instances.hpp"
#include "mesh_pipelines.hpp"
#include "owned.hpp"

namespace aurore::scene_renderer {

// The procedural ground grass (ADR-0037 section 1, 0038:T003b): blades generated and culled on the
// GPU around the camera, then drawn indirectly into the shadow cascades and the scene pass.
class GrassFeature {
public:
    // Not `enabled`: no frame has grass.
    GrassFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled,
                 bool entity_ids);

    // After VegetationFeature::prepare, whose record it completes. Rebuilds the buffer when the
    // terrain's revision or size changed; grass that cannot be drawn is logged once per cause.
    void prepare(FrameView& frame, const FrameInput& input);
    // The argument reset, the generation and the clamp to the buffer's capacity. When a bind is
    // refused, which is logged, the frame draws no grass.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                    const FrameView& frame);

    void draw(rhi::CommandList& cmd, const FrameView& frame) const;
    // Draws into the cascades that a blade's shadow can reach.
    void draw_shadow(rhi::CommandList& cmd, FrameView& frame, std::uint32_t cascade) const;

private:
    // Keeps the buffer of `input`'s terrain; false when there is none to generate from.
    [[nodiscard]] bool update_buffer(FrameView& frame, const GrassInput& input);
    void release_buffer();
    void dispatch(rhi::CommandList& cmd, const FrameView& frame, std::uint32_t mode,
                  std::uint32_t groups_x, std::uint32_t groups_y);
    void draw_indirect(rhi::CommandList& cmd) const;

    rhi::Device& device_;
    // All invalid when not enabled.
    OwnedPipeline generate_pipeline_;
    std::array<OwnedPipeline, kLitModes.size()> lit_pipelines_;
    OwnedPipeline shadow_pipeline_;
    OwnedBuffer strip_vertices_; // one blade
    OwnedBuffer strip_indices_;

    // The buffer of one terrain revision, recreated like VegetationFeature's. One whose creation
    // failed is not retried until the terrain changes.
    OwnedBuffer buffer_;
    bool has_revision_ = false;
    std::uint64_t revision_ = 0;
    std::uint32_t sample_count_ = 0;
    GrassBufferLayout layout_;
    std::string warning_; // the last cause logged

    // This frame's.
    std::uint32_t material_index_ = 0;
    std::uint32_t texture_index_ = kNoTexture;
    bool active_ = false;    // it has grass to generate
    bool generated_ = false; // its graph generates it, and no bind was refused
};

} // namespace aurore::scene_renderer
