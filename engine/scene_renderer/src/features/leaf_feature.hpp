#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/leaf_logic.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "frame_view.hpp"
#include "owned.hpp"

namespace aurore::scene_renderer {

// The leaves around the camera (ADR-0056 Decision 5): a compute pass moves them over the ground
// map, and a pass after the scene's draws them over its colour and depth with the light of its
// surfaces. It is a pass of its own because it has no entity ids, so that picking ignores the
// leaves. A scene without trees or without an amount has neither pass.
class LeafFeature {
public:
    // Not `enabled` (a preview renderer): no frame has leaves.
    LeafFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled);

    // After the ground map's. Sets FrameStats::leaves.
    void prepare(FrameView& frame, const FrameInput& input);
    // The records of a frame with leaves: null and none without.
    [[nodiscard]] const LeafParams* record() const noexcept;
    [[nodiscard]] std::span<const LeafCrown> crowns() const noexcept;

    // After the ground map's pass.
    void add_simulation(render_graph::RenderGraph& graph, const FrameTextures& textures,
                        const FrameView& frame);
    // After the scene pass.
    void add_drawing(render_graph::RenderGraph& graph, const FrameTextures& textures,
                     const FrameView& frame);

private:
    [[nodiscard]] bool ensure_slots(std::uint32_t count);
    void record_simulation(rhi::CommandList& cmd, const FrameView& frame,
                           rhi::ImageHandle ground_map);
    void record_drawing(rhi::CommandList& cmd, const FrameView& frame) const;

    rhi::Device& device_;
    OwnedPipeline simulation_pipeline_; // these are invalid when not enabled
    // Without and with the sun's shadows (bit 0), and the spots' (bit 1).
    std::array<OwnedPipeline, 4> drawing_pipelines_;
    OwnedBuffer indices_;

    OwnedBuffer slots_;
    std::uint32_t slot_count_ = 0;                  // of the buffer, or the count that failed
    render_graph::GraphBufferHandle graph_slots_{}; // of this frame
    LeafParams params_{};
    std::uint32_t drawn_ = 0; // slots, in this frame
    bool unlit_ = false;
    bool simulated_ = false;

    std::vector<LeafCrown> crowns_;               // of the vegetation's trees
    std::vector<LeafCrown> near_;                 // of this frame
    std::optional<std::uint64_t> crown_revision_; // of the vegetation they are from
    std::optional<double> last_time_;       // the clock of the last frame, with leaves or without
    std::optional<core::Vec3> last_camera_; // of the last frame with leaves
};

} // namespace aurore::scene_renderer
