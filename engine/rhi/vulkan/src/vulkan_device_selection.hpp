#pragma once

#include "vulkan_common.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace aurore::rhi {

struct VulkanDeviceInfo {
    VkPhysicalDevice physical_device = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue graphics_queue = VK_NULL_HANDLE;
    uint32_t queue_family_index = 0;
    std::string device_name;
    VkPhysicalDeviceProperties properties{};
};

class VulkanDeviceSelection {
public:
    static VulkanDeviceInfo create_device(VkInstance instance, VkSurfaceKHR surface);
};

} // namespace aurore::rhi
