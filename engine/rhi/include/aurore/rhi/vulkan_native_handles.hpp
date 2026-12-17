#pragma once

#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/device.hpp>

#include <cstdint>
#include <vulkan/vulkan.h>

// Narrow escape hatch for tool code (the editor) that bridges to a library needing raw Vulkan
// handles (Dear ImGui's Vulkan backend). Engine and gameplay code never use it (ADR-0003), and no
// backend-agnostic RHI header includes it. Every function throws std::bad_cast when `device` or
// `cmd` was not created by the Vulkan backend.
namespace aurore::rhi::vulkan {

struct NativeHandles {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue graphics_queue = VK_NULL_HANDLE;
    std::uint32_t queue_family_index = 0;
    VkFormat swapchain_color_format = VK_FORMAT_UNDEFINED;
    std::uint32_t swapchain_image_count = 0;
};

[[nodiscard]] NativeHandles native_handles(Device& device);

// The raw VkImageView backing `image`, which must come from this device's create_image (the
// editor viewport registers it with ImGui_ImplVulkan_AddTexture).
[[nodiscard]] VkImageView image_view_handle(Device& device, ImageHandle image);

// The raw VkCommandBuffer `cmd` records into; valid only during a Device::render_frame callback.
[[nodiscard]] VkCommandBuffer command_buffer_handle(CommandList& cmd);

} // namespace aurore::rhi::vulkan
