#pragma once

#include <aurore/gpu_layouts/material.hpp>
#include <aurore/render_graph/graph.hpp>
#include <aurore/scene_renderer/cover_logic.hpp>
#include <aurore/shader_system/shader_library.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "frame_view.hpp"
#include "owned.hpp"
#include "persistent_image.hpp"

namespace aurore::scene_renderer {

// The map from above (ADR-0056 Decision 3): the depth of the highest surface around the camera, of
// the meshes that cast shadows, the terrain and the plants, for what falls on them. Only a frame
// that needs it has it, and it is drawn again only when it moves or what it holds changes, for a
// change of the poses alone at most ten times per second (ADR-0057 Decision 5). Its record also
// carries the wetness of the scene's open surfaces, which it follows over time (Decision 6).
//
// A frame with leaves also has the ground map: the same without the plants, for the leaves that
// fall from the crowns. Both are drawn together and share the record.
class CoverFeature {
public:
    // Not `enabled`: no frame has it.
    CoverFeature(rhi::Device& device, shader_system::ShaderLibrary& shaders, bool enabled,
                 rhi::Format output_format);

    // After the plan and the culling of the meshes, before the terrain and the plants. Sets
    // `frame.above` when this frame draws the map, and marks the meshes that are in it.
    void prepare(FrameView& frame, const FrameInput& input);

    // Draws the casters of kAboveView, once the plants are culled: the solid ones into both maps.
    void add_passes(render_graph::RenderGraph& graph, FrameTextures& textures,
                    const FrameView& frame,
                    const std::function<void(rhi::CommandList&)>& draw_solid,
                    const std::function<void(rhi::CommandList&)>& draw_plants);
    // The debug view, in place of the post pass; false when this frame has no map.
    [[nodiscard]] bool add_view(render_graph::RenderGraph& graph, const FrameTextures& textures,
                                const FrameView& frame);

    // No image, and a record with nothing but the wetness, when the frame has no map.
    [[nodiscard]] CoverMap map() const noexcept;
    // Whether the lit pass of `view` can read the map: this graph draws it, or an earlier one did.
    [[nodiscard]] bool readable(const FrameView& frame, const ViewDesc& view) const noexcept;

private:
    // What the map shows. A plant's wind is not part of it: the map holds the plants at rest.
    struct Mesh {
        rhi::BufferHandle position_buffer;
        rhi::BufferHandle index_buffer;
        std::uint32_t first_index = 0;
        std::uint32_t index_count = 0;
        std::uint32_t material_index = 0; // of a masked one, like the texture
        std::uint32_t texture_index = 0;
        core::Mat4 model{1.0F};
        friend bool operator==(const Mesh&, const Mesh&) = default;
    };
    struct Content {
        core::Vec3 center{0.0F};
        QualityProfile quality{};
        std::vector<Mesh> meshes;
        std::vector<std::byte> materials;
        std::vector<rhi::BufferHandle> chunks;
        core::Vec3 terrain_translation{0.0F};
        std::optional<std::uint64_t> plants_revision;
        bool ground = false; // with the ground map
        friend bool operator==(const Content&, const Content&) = default;
    };

    // The content of a frame, and the joints that move it.
    struct Shown {
        Content content;
        std::vector<core::Mat4> pose;
        double seconds = 0.0; // the frame's time
    };

    [[nodiscard]] Shown shown_in(FrameView& frame, const FrameInput& input) const;
    // Whether the map no longer holds what this frame shows.
    [[nodiscard]] bool is_due() const;
    // The wetness of this frame.
    void follow_rain(const FrameInput& input);
    [[nodiscard]] PersistentImage create_map(std::uint32_t size);
    [[nodiscard]] bool ensure_map(std::uint32_t size);
    [[nodiscard]] bool ensure_ground(std::uint32_t size, bool wanted);
    void release() noexcept;

    rhi::Device& device_;
    OwnedPipeline view_pipeline_; // invalid when not enabled

    PersistentImage map_;
    std::uint32_t size_ = 0; // of the map, also of one that the device refused
    PersistentImage ground_;
    std::uint32_t ground_size_ = 0; // likewise
    CoverParams params_{};          // this frame's
    Shown shown_;                   // this frame's
    std::optional<Shown> drawn_;

    float wetness_ = 0.0F;
    std::optional<double> last_time_; // of the wetness (s)
};

} // namespace aurore::scene_renderer
