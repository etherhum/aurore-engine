#pragma once

#include <aurore/core/math.hpp>
#include <aurore/rhi/handles.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "frame_view.hpp"

namespace aurore::scene_renderer {

// What a depth map shows of the meshes and the plants, for a map that is kept until that changes:
// the map from above and those of the spots. A plant's wind is not part of it: such a map holds the
// plants at rest.
struct CasterContent {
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
    std::vector<Mesh> meshes;
    std::vector<std::byte> materials; // when something in the map is cut out by them
    std::optional<std::uint64_t> plants_revision;
    friend bool operator==(const CasterContent&, const CasterContent&) = default;
};

struct CastersInView {
    CasterContent content;
    std::vector<core::Mat4> pose;   // the joints that move them
    std::vector<std::size_t> draws; // the meshes, by their index in the frame's plan
};

// The meshes of the frame's plan that cast a shadow inside a view (its depth planes only with
// `depth_planes`), and the frame's plants.
[[nodiscard]] CastersInView casters_in_view(const FrameView& frame, const FrameInput& input,
                                            const core::Mat4& view_projection, bool depth_planes);

} // namespace aurore::scene_renderer
