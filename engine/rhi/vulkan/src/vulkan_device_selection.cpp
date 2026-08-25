#include "vulkan_device_selection.hpp"

#include <cstring>
#include <optional>
#include <stdexcept>
#include <vector>

namespace aurore::rhi {

namespace {

const std::vector<const char*> kRequiredDeviceExtensions = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME,
};

struct QueueFamilyIndices {
    std::optional<uint32_t> universal_family;

    [[nodiscard]] bool is_complete() const noexcept {
        return universal_family.has_value();
    }
};

QueueFamilyIndices find_queue_families(VkPhysicalDevice device, VkSurfaceKHR surface) {
    QueueFamilyIndices indices;

    uint32_t queue_family_count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queue_family_count, nullptr);
    std::vector<VkQueueFamilyProperties> queue_families(queue_family_count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queue_family_count, queue_families.data());

    for (uint32_t i = 0; i < queue_family_count; ++i) {
        const auto& q = queue_families[i];
        const bool has_graphics = (q.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
        const bool has_compute = (q.queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;
        const bool has_transfer = (q.queueFlags & VK_QUEUE_TRANSFER_BIT) != 0;

        VkBool32 present_support = VK_FALSE;
        if (surface != VK_NULL_HANDLE) {
            vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &present_support);
        } else {
            present_support = VK_TRUE;
        }

        // Universal queue: graphics + compute + transfer + present
        if (has_graphics && has_compute && has_transfer && present_support) {
            indices.universal_family = i;
            break;
        }
    }

    return indices;
}

bool check_device_extension_support(VkPhysicalDevice device) {
    uint32_t extension_count = 0;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extension_count, nullptr);
    std::vector<VkExtensionProperties> available_extensions(extension_count);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extension_count, available_extensions.data());

    for (const char* required : kRequiredDeviceExtensions) {
        bool found = false;
        for (const auto& ext : available_extensions) {
            if (std::strcmp(required, ext.extensionName) == 0) {
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
    }
    return true;
}

int rate_device_suitability(VkPhysicalDevice device, VkSurfaceKHR surface) {
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(device, &properties);

    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(device, &features);

    const QueueFamilyIndices indices = find_queue_families(device, surface);
    if (!indices.is_complete() || !check_device_extension_support(device)) {
        return 0;
    }

    int score = 1;
    if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
        score += 1000;
    } else if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
        score += 500;
    }

    return score;
}

} // namespace

VulkanDeviceInfo VulkanDeviceSelection::create_device(VkInstance instance, VkSurfaceKHR surface) {
    uint32_t device_count = 0;
    VK_CHECK(vkEnumeratePhysicalDevices(instance, &device_count, nullptr));
    if (device_count == 0) {
        AURORE_LOG_FATAL("RHI", "No Vulkan-capable physical devices found.");
        throw std::runtime_error("No Vulkan physical devices found.");
    }

    std::vector<VkPhysicalDevice> devices(device_count);
    VK_CHECK(vkEnumeratePhysicalDevices(instance, &device_count, devices.data()));

    VkPhysicalDevice selected_device = VK_NULL_HANDLE;
    int highest_score = 0;

    for (const auto& device : devices) {
        const int score = rate_device_suitability(device, surface);
        if (score > highest_score) {
            highest_score = score;
            selected_device = device;
        }
    }

    if (selected_device == VK_NULL_HANDLE) {
        AURORE_LOG_FATAL("RHI", "Failed to find a suitable GPU with universal queue and required extensions.");
        throw std::runtime_error("Failed to find suitable GPU.");
    }

    VulkanDeviceInfo info{};
    info.physical_device = selected_device;
    vkGetPhysicalDeviceProperties(selected_device, &info.properties);
    info.device_name = info.properties.deviceName;

    const QueueFamilyIndices indices = find_queue_families(selected_device, surface);
    info.queue_family_index = indices.universal_family.value();

    AURORE_LOG_INFO("RHI", "Selected GPU: {} (driver {}.{}.{}, API {}.{}.{})",
                    info.device_name,
                    VK_VERSION_MAJOR(info.properties.driverVersion),
                    VK_VERSION_MINOR(info.properties.driverVersion),
                    VK_VERSION_PATCH(info.properties.driverVersion),
                    VK_VERSION_MAJOR(info.properties.apiVersion),
                    VK_VERSION_MINOR(info.properties.apiVersion),
                    VK_VERSION_PATCH(info.properties.apiVersion));

    const float queue_priority = 1.0F;
    VkDeviceQueueCreateInfo queue_create_info{};
    queue_create_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue_create_info.queueFamilyIndex = info.queue_family_index;
    queue_create_info.queueCount = 1;
    queue_create_info.pQueuePriorities = &queue_priority;

    // Vulkan 1.3 features: dynamicRendering & synchronization2
    VkPhysicalDeviceVulkan13Features features13{};
    features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    features13.dynamicRendering = VK_TRUE;
    features13.synchronization2 = VK_TRUE;

    // Vulkan 1.2 features: bufferDeviceAddress & descriptorIndexing
    VkPhysicalDeviceVulkan12Features features12{};
    features12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    features12.bufferDeviceAddress = VK_TRUE;
    features12.descriptorIndexing = VK_TRUE;
    features12.pNext = &features13;

    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &features12;

    VkDeviceCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    create_info.pNext = &features2;
    create_info.queueCreateInfoCount = 1;
    create_info.pQueueCreateInfos = &queue_create_info;
    create_info.enabledExtensionCount = static_cast<uint32_t>(kRequiredDeviceExtensions.size());
    create_info.ppEnabledExtensionNames = kRequiredDeviceExtensions.data();

    VK_CHECK(vkCreateDevice(selected_device, &create_info, nullptr, &info.device));
    vkGetDeviceQueue(info.device, info.queue_family_index, 0, &info.graphics_queue);

    AURORE_LOG_INFO("RHI", "Vulkan logical device created with universal queue family index {}.",
                    info.queue_family_index);

    return info;
}

} // namespace aurore::rhi
