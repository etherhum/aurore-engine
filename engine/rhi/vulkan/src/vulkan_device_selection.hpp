#pragma once

#include <aurore/rhi/device.hpp>

#include <cstdint>
#include <string>
#include <vector>

#include "vulkan_common.hpp"

namespace aurore::rhi {

struct VulkanDeviceInfo {
    VkPhysicalDevice physical_device = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue graphics_queue = VK_NULL_HANDLE;
    uint32_t queue_family_index = 0;
    // Null without DeviceCapabilities::async_compute.
    VkQueue compute_queue = VK_NULL_HANDLE;
    uint32_t compute_family_index = 0;
    std::uint32_t timestamp_valid_bits = 0;
    std::string device_name;
    VkPhysicalDeviceProperties properties{};
    // > 1 when the device supports and the logical device enabled samplerAnisotropy
    // (min(16, maxSamplerAnisotropy)); 0 when anisotropic filtering is unavailable.
    float max_sampler_anisotropy = 0.0F;
    // multiDrawIndirect and drawIndirectFirstInstance, enabled when supported (ADR-0037 section 8).
    DeviceCapabilities capabilities{};
    bool draw_indirect_first_instance = false;
};

class VulkanDeviceSelection {
public:
    static VulkanDeviceInfo create_device(VkInstance instance, VkSurfaceKHR surface);
};

} // namespace aurore::rhi
