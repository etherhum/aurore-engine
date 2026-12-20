#pragma once

#include <aurore/render_graph/graph.hpp>
#include <aurore/rhi/sync.hpp>

#include <cstdint>
#include <string>
#include <utility>

#include "owned.hpp"

namespace aurore::scene_renderer {

// An image a module keeps from frame to frame and imports into each graph that uses it. A pass
// that records its contents sets `written`. One whose bind is refused does not, so the next graph
// takes an image that was never filled as holding nothing, whatever layout this one left it in.
struct PersistentImage {
    OwnedImage image;
    bool written = false;
    // Where every graph leaves it: the state of its first use in the next one.
    rhi::ResourceState rest = rhi::ResourceState::ShaderReadOnly;
    bool storage = false; // created with storage usage

    [[nodiscard]] rhi::ImageHandle handle() const noexcept {
        return image.get();
    }
    [[nodiscard]] render_graph::GraphImageHandle import_into(render_graph::RenderGraph& graph,
                                                             std::string name,
                                                             std::uint32_t array_layers = 1,
                                                             std::uint32_t mip_levels = 1) const {
        return graph.import_image(std::move(name),
                                  {.image = image.get(),
                                   .initial_state = written ? rest : rhi::ResourceState::Undefined,
                                   .final_state = rest,
                                   .mip_levels = mip_levels,
                                   .array_layers = array_layers,
                                   .storage = storage});
    }
};

} // namespace aurore::scene_renderer
