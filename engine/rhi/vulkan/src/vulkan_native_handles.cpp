#include <aurore/rhi/vulkan_native_handles.hpp>

#include "vulkan_command_list.hpp"
#include "vulkan_device.hpp"

namespace aurore::rhi::vulkan {

NativeHandles native_handles(Device& device) {
    auto& vk_device = dynamic_cast<VulkanDevice&>(device);
    const VulkanDeviceInfo& info = vk_device.info();

    NativeHandles handles{};
    handles.instance = vk_device.instance_handle();
    handles.physical_device = info.physical_device;
    handles.device = info.device;
    handles.graphics_queue = info.graphics_queue;
    handles.queue_family_index = info.queue_family_index;
    handles.swapchain_color_format = vk_device.swapchain_color_format();
    handles.swapchain_image_count = vk_device.swapchain_image_count();
    return handles;
}

VkCommandBuffer command_buffer_handle(CommandList& cmd) {
    return dynamic_cast<VulkanCommandList&>(cmd).native_handle();
}

VkImageView image_view_handle(Device& device, ImageHandle image) {
    return dynamic_cast<VulkanDevice&>(device).image_view_handle(image);
}

} // namespace aurore::rhi::vulkan
