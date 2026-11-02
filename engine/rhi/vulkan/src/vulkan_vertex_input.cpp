#include "vulkan_vertex_input.hpp"

#include <limits>
#include <stdexcept>

namespace aurore::rhi {

VkVertexInputRate translate_input_rate(VertexInputRate rate) {
    switch (rate) {
    case VertexInputRate::Vertex:
        return VK_VERTEX_INPUT_RATE_VERTEX;
    case VertexInputRate::Instance:
        return VK_VERTEX_INPUT_RATE_INSTANCE;
    }
    throw std::invalid_argument("Unknown VertexInputRate");
}

void validate_vertex_buffer_binding(std::uint32_t first_binding, std::size_t buffer_count,
                                    std::size_t offset_count) {
    if (buffer_count == 0) {
        throw std::invalid_argument("bind_vertex_buffers requires at least one buffer");
    }
    if (offset_count != buffer_count) {
        throw std::invalid_argument("bind_vertex_buffers requires one offset per buffer");
    }
    if (first_binding >= kMaxVertexBindings ||
        buffer_count > static_cast<std::size_t>(kMaxVertexBindings - first_binding)) {
        throw std::invalid_argument("bind_vertex_buffers binding range exceeds the RHI limit");
    }
}

void validate_instance_range(std::uint32_t instance_count, std::uint32_t first_instance) {
    if (first_instance > std::numeric_limits<std::uint32_t>::max() - instance_count) {
        throw std::invalid_argument("draw_indexed first_instance + instance_count overflows");
    }
}

} // namespace aurore::rhi
