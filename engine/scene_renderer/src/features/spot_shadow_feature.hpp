#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/spot_shadow_logic.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "frame_view.hpp"
#include "persistent_image.hpp"

namespace aurore::scene_renderer {

// The shadow maps of the spots (ADR-0058 Decision 6): one image with a layer for each of the
// kSpotShadowCount spots that have one. It exists only while a spot of the scene asks for a shadow,
// and a frame draws a layer only for a spot whose light the camera may see.
class SpotShadowFeature {
public:
    using Records = std::array<SpotShadowData, kSpotShadowCount>;
    // Draws casters into one map, inside its rendering.
    using DrawCasters = std::function<void(rhi::CommandList&, std::uint32_t view)>;

    // Not `enabled`: no spot has a shadow.
    SpotShadowFeature(rhi::Device& device, bool enabled);

    // Gives the maps to the spots of the frame and names them in its lights. Before the culling.
    void prepare(FrameView& frame, const FrameInput& input);
    // One depth pass for each map of the frame.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                    const FrameView& frame, const DrawCasters& casters);

    [[nodiscard]] const Records& records() const noexcept {
        return records_;
    }
    // A D32_SFLOAT array; a stand-in of 1 x 1 texels while there are no maps.
    [[nodiscard]] rhi::ImageHandle shadow_map() const noexcept {
        return map_.handle().valid() ? map_.handle() : stand_in_.get();
    }
    // The spots of the last frame that asked for a shadow and light something in view, but have no
    // map.
    [[nodiscard]] std::span<const std::uint64_t> without_shadow() const noexcept {
        return without_;
    }

private:
    [[nodiscard]] OwnedImage create_image(std::uint32_t size) const;
    [[nodiscard]] bool ensure_map();

    rhi::Device& device_;
    bool enabled_;
    OwnedImage stand_in_;
    PersistentImage map_;
    bool refused_ = false; // the device did not create it: not tried again
    SpotShadowSlots slots_;
    Records records_{};
    std::vector<std::uint64_t> without_;
};

} // namespace aurore::scene_renderer
