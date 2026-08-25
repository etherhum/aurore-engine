#pragma once

#include "vulkan_common.hpp"

#include <aurore/rhi/sync.hpp>
#include <span>

namespace aurore::rhi {

struct StateTranslation {
    VkPipelineStageFlags2 stage = 0;
    VkAccessFlags2 access = 0;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

[[nodiscard]] StateTranslation translate_state(ResourceState state) noexcept;

[[nodiscard]] VkImageMemoryBarrier2 make_image_barrier(VkImage image, ResourceState before,
                                                       ResourceState after,
                                                       VkImageAspectFlags aspect_mask =
                                                           VK_IMAGE_ASPECT_COLOR_BIT) noexcept;

[[nodiscard]] VkBufferMemoryBarrier2 make_buffer_barrier(VkBuffer buffer, ResourceState before,
                                                         ResourceState after,
                                                         VkDeviceSize offset = 0,
                                                         VkDeviceSize size = VK_WHOLE_SIZE) noexcept;

void cmd_pipeline_barrier2(VkCommandBuffer cmd,
                           std::span<const VkImageMemoryBarrier2> image_barriers,
                           std::span<const VkBufferMemoryBarrier2> buffer_barriers = {}) noexcept;

} // namespace aurore::rhi
