#include "vulkan_barriers.hpp"

namespace aurore::rhi {

StateTranslation translate_state(ResourceState state) noexcept {
    switch (state) {
    case ResourceState::Undefined:
        return {
            .stage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT,
            .access = 0,
            .layout = VK_IMAGE_LAYOUT_UNDEFINED,
        };
    case ResourceState::TransferSrc:
        return {
            .stage = VK_PIPELINE_STAGE_2_TRANSFER_BIT,
            .access = VK_ACCESS_2_TRANSFER_READ_BIT,
            .layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        };
    case ResourceState::TransferDst:
        return {
            .stage = VK_PIPELINE_STAGE_2_TRANSFER_BIT,
            .access = VK_ACCESS_2_TRANSFER_WRITE_BIT,
            .layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        };
    case ResourceState::VertexBufferRead:
        return {
            .stage = VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT,
            .access = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT,
            .layout = VK_IMAGE_LAYOUT_UNDEFINED,
        };
    case ResourceState::ColorAttachmentWrite:
        return {
            .stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            // Blending and LoadOp::Load also read.
            .access =
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        };
    case ResourceState::PresentSrc:
        return {
            .stage = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT,
            .access = 0,
            .layout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        };
    case ResourceState::ShaderReadOnly:
        return {
            .stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            .access = VK_ACCESS_2_SHADER_READ_BIT,
            .layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        };
    case ResourceState::DepthAttachmentWrite:
        return {
            .stage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                     VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            .access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                      VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            .layout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        };
    case ResourceState::ComputeWrite:
        return {
            .stage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            .access = VK_ACCESS_2_SHADER_WRITE_BIT,
            .layout = VK_IMAGE_LAYOUT_GENERAL,
        };
    case ResourceState::ComputeShaderReadOnly:
        return {
            .stage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            .access = VK_ACCESS_2_SHADER_READ_BIT,
            .layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        };
    case ResourceState::IndirectArgumentRead:
        return {
            .stage = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT,
            .access = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT,
            .layout = VK_IMAGE_LAYOUT_UNDEFINED,
        };
    case ResourceState::ComputeReadWrite:
        return {
            .stage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            .access = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT,
            .layout = VK_IMAGE_LAYOUT_GENERAL,
        };
    case ResourceState::IndexBufferRead:
        return {
            .stage = VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT,
            .access = VK_ACCESS_2_INDEX_READ_BIT,
            .layout = VK_IMAGE_LAYOUT_UNDEFINED,
        };
    }
    return {
        .stage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT,
        .access = 0,
        .layout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
}

VkImageMemoryBarrier2 make_image_barrier(VkImage image, ResourceState before, ResourceState after,
                                         VkImageAspectFlags aspect_mask,
                                         std::uint32_t base_mip_level, std::uint32_t level_count,
                                         std::uint32_t base_array_layer,
                                         std::uint32_t layer_count) noexcept {
    auto src = translate_state(before);
    const auto dst = translate_state(after);

    if (before == ResourceState::Undefined && after == ResourceState::ColorAttachmentWrite) {
        src.stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    }

    VkImageMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.srcStageMask = src.stage;
    barrier.srcAccessMask = src.access;
    barrier.dstStageMask = dst.stage;
    barrier.dstAccessMask = dst.access;
    barrier.oldLayout = src.layout;
    barrier.newLayout = dst.layout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = aspect_mask;
    barrier.subresourceRange.baseMipLevel = base_mip_level;
    barrier.subresourceRange.levelCount = level_count;
    barrier.subresourceRange.baseArrayLayer = base_array_layer;
    barrier.subresourceRange.layerCount = layer_count;

    return barrier;
}

VkBufferMemoryBarrier2 make_buffer_barrier(VkBuffer buffer, ResourceState before,
                                           ResourceState after, VkDeviceSize offset,
                                           VkDeviceSize size) noexcept {
    const auto src = translate_state(before);
    const auto dst = translate_state(after);

    VkBufferMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    barrier.srcStageMask = src.stage;
    barrier.srcAccessMask = src.access;
    barrier.dstStageMask = dst.stage;
    barrier.dstAccessMask = dst.access;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = buffer;
    barrier.offset = offset;
    barrier.size = size;

    return barrier;
}

VkMemoryBarrier2 make_memory_barrier(ResourceState before, ResourceState after) noexcept {
    const auto src = translate_state(before);
    const auto dst = translate_state(after);

    VkMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    barrier.srcStageMask = src.stage;
    barrier.srcAccessMask = src.access;
    barrier.dstStageMask = dst.stage;
    barrier.dstAccessMask = dst.access;

    return barrier;
}

void cmd_pipeline_barrier2(VkCommandBuffer cmd,
                           std::span<const VkImageMemoryBarrier2> image_barriers,
                           std::span<const VkBufferMemoryBarrier2> buffer_barriers,
                           std::span<const VkMemoryBarrier2> memory_barriers) noexcept {
    VkDependencyInfo dep_info{};
    dep_info.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep_info.memoryBarrierCount = static_cast<uint32_t>(memory_barriers.size());
    dep_info.pMemoryBarriers = memory_barriers.data();
    dep_info.imageMemoryBarrierCount = static_cast<uint32_t>(image_barriers.size());
    dep_info.pImageMemoryBarriers = image_barriers.data();
    dep_info.bufferMemoryBarrierCount = static_cast<uint32_t>(buffer_barriers.size());
    dep_info.pBufferMemoryBarriers = buffer_barriers.data();

    vkCmdPipelineBarrier2(cmd, &dep_info);
}

void restrict_to_compute_queue(VkPipelineStageFlags2& stages, VkAccessFlags2& access) noexcept {
    constexpr VkPipelineStageFlags2 kStages =
        VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT | VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT |
        VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
        VK_PIPELINE_STAGE_2_TRANSFER_BIT | VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    if ((stages & ~kStages) != 0) {
        stages = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        access = 0;
    }
}

} // namespace aurore::rhi
