#pragma once

#include <aurore/shader_system/shader_library.hpp>

#include <array>
#include <cstdint>
#include <vector>

#include "frame_view.hpp"
#include "mesh_pipelines.hpp"
#include "owned.hpp"

namespace aurore::scene_renderer {

// The heightfield terrain (ADR-0035, 0037:T002). It adds no pass: it draws into the scene pass and
// the shadow cascades, from buffers its caller owns.
class TerrainFeature {
public:
    TerrainFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool entity_ids);

    // Picks the chunks of the view, of each cascade and of each spot's shadow map, appends their
    // instances to the frame's plan and returns the terrain's material record (zeroed without a
    // terrain). Nothing of `terrain` is kept by reference; null, or one that is not drawable, draws
    // nothing.
    [[nodiscard]] TerrainParams prepare(FrameView& frame, const TerrainInput* terrain);

    void draw(rhi::CommandList& cmd, const FrameView& frame) const;
    // Into a view that only takes depth (frame_view.hpp).
    void draw_shadow(rhi::CommandList& cmd, const FrameView& frame, std::uint32_t view) const;

private:
    std::array<OwnedPipeline, kLitModes.size()> lit_pipelines_;
    OwnedPipeline shadow_pipeline_;

    // This frame's.
    std::vector<TerrainChunk> chunks_;
    std::array<rhi::BufferHandle, kTerrainLodLevels> index_buffers_{};
    std::array<std::uint32_t, kTerrainLodLevels> index_counts_{};
    TerrainPlan plan_;
};

} // namespace aurore::scene_renderer
