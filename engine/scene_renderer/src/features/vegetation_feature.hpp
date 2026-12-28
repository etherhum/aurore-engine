#pragma once

#include <aurore/gpu_layouts/vegetation.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "frame_view.hpp"
#include "generated_instances.hpp"
#include "mesh_pipelines.hpp"
#include "owned.hpp"

namespace aurore::scene_renderer {

// The stored plants (ADR-0037 sections 3 and 5): culled on the GPU for the view and each cascade,
// with a version of each part (ADR-0053), then drawn indirectly into the shadow cascades and the
// scene pass. A frame that draws the map from above or a spot's shadow map culls for it too.
class VegetationFeature {
public:
    // Not `enabled`: no frame draws plants.
    VegetationFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled,
                      bool entity_ids);

    // Rebuilds the buffer when the input's revision changed; an input that cannot be drawn is
    // logged once per revision and draws nothing. Fills the frame's vegetation record, whose views
    // and wind the grass uses too.
    void prepare(FrameView& frame, const FrameInput& input);
    // The passes that choose and write the instances of every view. When a bind is refused, which
    // is logged, the frame draws no plants.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                    const FrameView& frame);

    void draw(rhi::CommandList& cmd, const FrameView& frame) const;
    // Into a cascade, a spot's map or kAboveView, which also takes the plants that cast no shadow.
    void draw_shadow(rhi::CommandList& cmd, const FrameView& frame, std::uint32_t depth_view) const;

private:
    void create_buffer(const VegetationInput& input, std::uint32_t extra_views);
    void dispatch(rhi::CommandList& cmd, const FrameView& frame,
                  const gpu_layouts::VegetationCullPushConstants& push, std::uint32_t threads);
    void draw_indirect(rhi::CommandList& cmd, std::uint32_t view, std::uint32_t draw) const;

    rhi::Device& device_;
    // All invalid when not enabled. The lit ones are [lit variant][mode].
    OwnedPipeline cull_pipeline_;
    std::array<std::array<OwnedPipeline, kLitModes.size()>, kLitVariantCount> lit_pipelines_;
    OwnedPipeline shadow_pipeline_;
    OwnedPipeline shadow_alpha_pipeline_;

    // The current revision's buffer: recreated, never rewritten from the CPU, so no frame in
    // flight reads a changed one. The rest describes what is in it.
    OwnedBuffer buffer_;
    std::optional<std::uint64_t> revision_;
    VegetationBufferLayout layout_;
    std::vector<VegetationDrawInput> draws_;
    std::vector<std::uint32_t> slot_bases_;
    std::vector<std::uint8_t> draw_casts_;
    // A draw whose type has no plant owns no instance slot. Its offset may be the buffer's end,
    // which must not be bound (KI-0024).
    std::vector<std::uint8_t> draw_has_plants_;
    std::uint32_t instance_count_ = 0;
    std::uint32_t type_count_ = 0;

    // The views after the cascades that the buffer has room for, and that it can have.
    std::uint32_t extra_views_ = 0;
    std::uint32_t most_extra_views_ = kVegetationExtraViewCount;
    // The view of each spot's map that this frame draws with plants, otherwise 0.
    std::array<std::uint32_t, kSpotShadowCount> spot_views_{};
    bool active_ = false; // this frame has plants to cull
    bool culled_ = false; // its graph culls them, and no bind was refused
};

} // namespace aurore::scene_renderer
