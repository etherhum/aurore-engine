#pragma once

#include <aurore/rhi/sync.hpp>

#include <span>

#include "vulkan_common.hpp"

namespace aurore::rhi {

struct StateTranslation {
    VkPipelineStageFlags2 stage = 0;
    VkAccessFlags2 access = 0;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

[[nodiscard]] StateTranslation translate_state(ResourceState state) noexcept;

[[nodiscard]] VkImageMemoryBarrier2
make_image_barrier(VkImage image, ResourceState before, ResourceState after,
                   VkImageAspectFlags aspect_mask = VK_IMAGE_ASPECT_COLOR_BIT,
                   std::uint32_t base_mip_level = 0, std::uint32_t level_count = 1,
                   std::uint32_t base_array_layer = 0, std::uint32_t layer_count = 1) noexcept;

[[nodiscard]] VkBufferMemoryBarrier2
make_buffer_barrier(VkBuffer buffer, ResourceState before, ResourceState after,
                    VkDeviceSize offset = 0, VkDeviceSize size = VK_WHOLE_SIZE) noexcept;

// Global (non-resource-specific) memory barrier (spec 0008 R3) - see
// aurore::rhi::CommandList::memory_barrier()'s comment for why this
// exists alongside the per-resource image/buffer barriers above.
[[nodiscard]] VkMemoryBarrier2 make_memory_barrier(ResourceState before,
                                                   ResourceState after) noexcept;

void cmd_pipeline_barrier2(VkCommandBuffer cmd,
                           std::span<const VkImageMemoryBarrier2> image_barriers,
                           std::span<const VkBufferMemoryBarrier2> buffer_barriers = {},
                           std::span<const VkMemoryBarrier2> memory_barriers = {}) noexcept;

// The command list of a compute-only queue cannot name graphics stages: work in them ran on the
// graphics queue, which a semaphore wait on every stage already covers.
void restrict_to_compute_queue(VkPipelineStageFlags2& stages, VkAccessFlags2& access) noexcept;

} // namespace aurore::rhi
