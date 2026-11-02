#pragma once

#include <aurore/rhi/pipeline.hpp>

#include <cstddef>
#include <cstdint>

#include "vulkan_common.hpp"

namespace aurore::rhi {

// Largest vertex-buffer binding index range the Vulkan specification
// guarantees on every implementation (minimum value of
// VkPhysicalDeviceLimits::maxVertexInputBindings). The RHI rejects
// ranges beyond it instead of depending on one device's larger limit.
inline constexpr std::uint32_t kMaxVertexBindings = 16;

// ADR-0020 section 3 (0021:T001): VertexInputRate -> VkVertexInputRate.
// Throws std::invalid_argument for a value outside the enum.
[[nodiscard]] VkVertexInputRate translate_input_rate(VertexInputRate rate);

// Validates the argument shape of CommandList::bind_vertex_buffers():
// at least one buffer, one offset per buffer, and the binding range
// [first_binding, first_binding + buffer_count) within kMaxVertexBindings.
// Throws std::invalid_argument naming the violated rule.
void validate_vertex_buffer_binding(std::uint32_t first_binding, std::size_t buffer_count,
                                    std::size_t offset_count);

// Validates the instance range of CommandList::draw_indexed():
// first_instance + instance_count must not overflow 32 bits.
// instance_count == 0 is a legal Vulkan no-op draw and is accepted.
// Throws std::invalid_argument on overflow.
void validate_instance_range(std::uint32_t instance_count, std::uint32_t first_instance);

} // namespace aurore::rhi
