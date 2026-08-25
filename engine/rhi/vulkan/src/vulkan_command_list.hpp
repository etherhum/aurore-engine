#pragma once

#include "vulkan_common.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_resources.hpp"

#include <aurore/rhi/command_list.hpp>

namespace aurore::rhi {

class VulkanCommandList final : public CommandList {
public:
    VulkanCommandList(VkCommandBuffer cmd, VkImage swapchain_image,
                      VkImageView swapchain_image_view, VkExtent2D extent,
                      VulkanResourceManager& resources, VulkanPipelineManager& pipelines);
    ~VulkanCommandList() override = default;

    void transition_swapchain_image(SwapchainImageBarrier barrier) override;
    void begin_rendering(const float clear_color[4]) override;
    void end_rendering() override;

    void bind_pipeline(PipelineHandle pipeline) override;
    void bind_vertex_buffer(BufferHandle buffer) override;
    void draw(std::uint32_t vertex_count) override;

private:
    VkCommandBuffer cmd_ = VK_NULL_HANDLE;
    VkImage swapchain_image_ = VK_NULL_HANDLE;
    VkImageView swapchain_image_view_ = VK_NULL_HANDLE;
    VkExtent2D extent_{};
    VulkanResourceManager& resources_;
    VulkanPipelineManager& pipelines_;
};

} // namespace aurore::rhi
