#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/shader_system/shader_library.hpp>
#include <aurore/shadows/cascade_data.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <utility>

#include "frame_view.hpp"
#include "persistent_image.hpp"

namespace aurore::scene_renderer {

// The sun's cascaded shadow map and the meshes' casters (ADR-0036 section 3).
class ShadowFeature {
public:
    using Cascades = std::array<shadows::ShadowCascadeData, shadows::kCascadeCount>;
    // Draws casters into one cascade, inside its rendering.
    using DrawCasters = std::function<void(rhi::CommandList&, std::uint32_t cascade)>;

    // Not `enabled`: no frame is shadowed, and the map is a 1 x 1 stand-in for the frame block.
    ShadowFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled);

    // A map of `quality`'s size, for use_map; a stand-in when not enabled. Throws
    // std::runtime_error, or what the device throws, when it cannot be created.
    [[nodiscard]] PersistentImage create_map(const ShadowQuality& quality) const;
    // Replaces the map, from the next frame on, by one of that frame's quality.
    void use_map(PersistentImage map) noexcept {
        map_ = std::move(map);
    }

    // Fits the cascades to the frame's camera and sun; false when the frame is not shadowed.
    [[nodiscard]] bool prepare(const FrameView& frame);
    // One depth pass per cascade, `other_casters` after the meshes: they may draw this frame's
    // plants and grass. A frame without shadows adds none, except to clear a map nothing has drawn
    // yet when the fog or the particles are about to bind it.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                    const FrameView& frame, const DrawCasters& other_casters);

    // The meshes of a view that only takes depth (frame_view.hpp), inside its rendering.
    void draw_meshes(rhi::CommandList& cmd, const FrameView& frame, std::uint32_t view) const;

    // Those of the last shadowed frame, filled up as fit_shadow_cascades does.
    [[nodiscard]] const Cascades& cascades() const noexcept {
        return cascades_;
    }
    // A D32_SFLOAT array with a layer per cascade of the quality.
    [[nodiscard]] rhi::ImageHandle shadow_map() const noexcept {
        return map_.handle();
    }

private:
    void draw_masked_meshes(rhi::CommandList& cmd, const FrameView& frame,
                            std::uint32_t view) const;

    rhi::Device& device_;
    bool enabled_;
    PersistentImage map_;
    OwnedPipeline pipeline_;
    OwnedPipeline alpha_pipeline_; // masked materials (0038:T001)
    Cascades cascades_{};
    // With a clock: how the last frame's maps lay, and where its light shone.
    std::array<shadows::CascadeHold, shadows::kCascadeCount> holds_{};
    core::Vec3 held_direction_{0.0F};
};

} // namespace aurore::scene_renderer
