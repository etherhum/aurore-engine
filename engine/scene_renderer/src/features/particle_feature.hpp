#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/particle_logic.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <array>
#include <cstdint>
#include <optional>

#include "frame_view.hpp"
#include "leaf_feature.hpp"
#include "owned.hpp"

namespace aurore::scene_renderer {

// The particles around the camera (ADR-0056): dust, pollen, rain and snow, and the leaves, which
// have a part of their own. A compute pass moves and
// lights them and stops rain and snow at the map from above, and a second pass draws them into an
// image of their own, which the post pass puts over the scene.
class ParticleFeature {
public:
    // Not `enabled` (a preview renderer): no frame has particles.
    ParticleFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled);

    // Sets FrameStats::particles. The record is zero in a frame without any.
    [[nodiscard]] ParticleParams prepare(FrameView& frame, const FrameInput& input);
    // After every pass that writes what lights them, and the clouds, whose air they are in.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures, FrameView& frame);
    [[nodiscard]] LeafFeature& leaves() noexcept {
        return leaves_;
    }

private:
    // The slots of one kind, kept from frame to frame.
    struct Slots {
        OwnedBuffer buffer;
        std::uint32_t count = 0; // of the buffer, or the count that failed
        std::uint32_t drawn = 0; // in this frame
    };
    [[nodiscard]] bool ensure_slots(Slots& slots, const ParticleKind& kind, std::uint32_t count);
    // `cover_map` is any depth image in a frame without a map from above.
    void record_simulation(rhi::CommandList& cmd, const FrameView& frame, std::uint32_t flags,
                           bool spot_shadows, rhi::ImageHandle cover_map);
    void record_drawing(rhi::CommandList& cmd, const FrameView& frame,
                        rhi::ImageHandle scene_depth) const;

    rhi::Device& device_;
    // These are invalid when not enabled. The simulation: without and with the spots' shadows.
    std::array<OwnedPipeline, 2> simulation_pipelines_;
    OwnedPipeline drawing_pipeline_;
    OwnedBuffer square_indices_;

    std::array<Slots, kParticleKindCount> slots_;
    std::optional<double> last_time_; // the clock of the last frame, with particles or without
    bool simulated_ = false;          // in this frame
    LeafFeature leaves_;
};

} // namespace aurore::scene_renderer
