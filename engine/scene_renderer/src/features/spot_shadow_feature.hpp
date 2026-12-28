#pragma once

#include <aurore/core/math.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/spot_shadow_logic.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "caster_content.hpp"
#include "frame_view.hpp"
#include "persistent_image.hpp"

namespace aurore::scene_renderer {

// The shadow maps of the spots (ADR-0058 Decision 6): one image with a layer for each of the
// kSpotShadowCount spots that have one. It exists only while a spot of the scene asks for a shadow.
// A frame draws a layer only for a spot whose light the camera may see, and only when the light or
// what it shines on changed since the layer was drawn. A layer holds the plants at rest.
class SpotShadowFeature {
public:
    using Records = std::array<SpotShadowData, kSpotShadowCount>;
    // Draws casters into one map, inside its rendering.
    using DrawCasters = std::function<void(rhi::CommandList&, std::uint32_t view)>;

    // Not `enabled`: no spot has a shadow.
    SpotShadowFeature(rhi::Device& device, bool enabled);

    // Gives the maps to the spots of the frame and names them in its lights. Before the plan.
    void prepare(FrameView& frame, const FrameInput& input);
    // Leaves in `frame.spot_views` only the maps that have to be drawn. After the plan, before the
    // culling.
    void keep_drawn_maps(FrameView& frame, const FrameInput& input);
    // One depth pass for each map that has to be drawn.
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
    [[nodiscard]] bool has_maps() const noexcept {
        return map_.handle().valid();
    }

private:
    // What a layer shows. The camera is a part of it only where it changes the terrain's shape.
    struct Shown {
        core::Mat4 view_projection{1.0F};
        QualityProfile quality{};
        CasterContent casters;
        std::vector<core::Mat4> pose;
        std::vector<rhi::BufferHandle> chunks{}; // of the terrain, at the levels it is drawn at
        core::Vec3 terrain_translation{0.0F};
        std::optional<core::Vec3> camera{};
        friend bool operator==(const Shown&, const Shown&) = default;
    };

    [[nodiscard]] static Shown shown_in(const FrameView& frame, const FrameInput& input,
                                        const core::Mat4& view_projection);
    [[nodiscard]] OwnedImage create_image(std::uint32_t size) const;
    [[nodiscard]] bool ensure_map(std::uint32_t size);
    void release() noexcept;

    rhi::Device& device_;
    bool enabled_;
    OwnedImage stand_in_;
    PersistentImage map_;
    std::uint32_t size_ = 0; // of the map, also of one that the device refused
    SpotShadowSlots slots_;
    std::array<Shown, kSpotShadowCount> shown_;                // of the maps this frame draws
    std::array<std::optional<Shown>, kSpotShadowCount> drawn_; // in the layers
    Records records_{};
    std::vector<std::uint64_t> without_;
};

} // namespace aurore::scene_renderer
