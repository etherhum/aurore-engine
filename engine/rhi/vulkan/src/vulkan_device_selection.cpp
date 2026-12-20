#include "vulkan_device_selection.hpp"

#include <algorithm>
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
    // Compute without graphics, with timestamps of the universal family's width.
    std::optional<uint32_t> async_compute_family;
    std::uint32_t timestamp_valid_bits = 0;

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
            indices.timestamp_valid_bits = q.timestampValidBits;
            break;
        }
    }
    for (uint32_t i = 0; i < queue_family_count; ++i) {
        const auto& q = queue_families[i];
        if ((q.queueFlags & VK_QUEUE_COMPUTE_BIT) != 0 &&
            (q.queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0 &&
            q.timestampValidBits == indices.timestamp_valid_bits) {
            indices.async_compute_family = i;
            break;
        }
    }

    return indices;
}

std::vector<VkExtensionProperties> device_extensions(VkPhysicalDevice device) {
    uint32_t extension_count = 0;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extension_count, nullptr);
    std::vector<VkExtensionProperties> available_extensions(extension_count);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extension_count,
                                         available_extensions.data());

    return available_extensions;
}

bool supports(const std::vector<VkExtensionProperties>& extensions, const char* name) {
    return std::ranges::any_of(
        extensions, [name](const auto& ext) { return std::strcmp(name, ext.extensionName) == 0; });
}

bool check_device_extension_support(VkPhysicalDevice device) {
    const auto extensions = device_extensions(device);
    for (const char* required : kRequiredDeviceExtensions) {
        if (!supports(extensions, required)) {
            return false;
        }
    }
    return true;
}

// A discrete GPU can expose a host-visible BAR alongside separate system memory.
// Report unified memory only when all heaps are local and a local type is host-visible.
bool has_unified_memory(VkPhysicalDevice device) {
    VkPhysicalDeviceMemoryProperties memory{};
    vkGetPhysicalDeviceMemoryProperties(device, &memory);
    for (std::uint32_t i = 0; i < memory.memoryHeapCount; ++i) {
        if ((memory.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) == 0) {
            return false;
        }
    }
    constexpr VkMemoryPropertyFlags shared =
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    for (std::uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
        if ((memory.memoryTypes[i].propertyFlags & shared) == shared) {
            return true;
        }
    }
    return false;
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

namespace {

// R5: verify all M3-required Vulkan 1.2/1.3 feature bits are actually
// supported by the selected physical device via vkGetPhysicalDeviceFeatures2
// *before* calling vkCreateDevice, rather than letting vkCreateDevice fail
// with an opaque VkResult. Logs a specific fatal message naming each
// missing feature and aborts device creation cleanly.
void verify_required_device_features(VkPhysicalDevice physical_device, DeviceCapabilities& caps,
                                     bool ray_tracing_pipeline) {
    VkPhysicalDeviceRayTracingPipelineFeaturesKHR ray{};
    ray.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR;
    VkPhysicalDeviceVulkan13Features features13{};
    features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    features13.pNext = ray_tracing_pipeline ? &ray : nullptr;

    VkPhysicalDeviceVulkan12Features features12{};
    features12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    features12.pNext = &features13;

    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &features12;

    vkGetPhysicalDeviceFeatures2(physical_device, &features2);
    caps.indirect_count = features12.drawIndirectCount == VK_TRUE;
    caps.hardware_ray_tracing = ray.rayTracingPipeline == VK_TRUE;

    bool all_supported = true;
    auto require = [&](VkBool32 supported, const char* name) {
        if (supported == VK_FALSE) {
            AURORE_LOG_FATAL("RHI", "Required Vulkan device feature not supported: {}", name);
            all_supported = false;
        }
    };

    // Vulkan 1.2 features (R4: Descriptor Indexing, R7: buffer device address).
    require(features12.descriptorIndexing, "descriptorIndexing");
    require(features12.shaderSampledImageArrayNonUniformIndexing,
            "shaderSampledImageArrayNonUniformIndexing");
    require(features12.descriptorBindingVariableDescriptorCount,
            "descriptorBindingVariableDescriptorCount");
    require(features12.runtimeDescriptorArray, "runtimeDescriptorArray");
    require(features12.bufferDeviceAddress, "bufferDeviceAddress");
    // The upload service's timeline (ADR-0043 Decision 8).
    require(features12.timelineSemaphore, "timelineSemaphore");
    // Not in spec 0003's minimum required list, but needed by
    // VulkanBindlessTable's VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT
    // / VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT usage (T003) — verified
    // here too rather than assumed.
    require(features12.descriptorBindingPartiallyBound, "descriptorBindingPartiallyBound");
    require(features12.descriptorBindingSampledImageUpdateAfterBind,
            "descriptorBindingSampledImageUpdateAfterBind");

    // Vulkan 1.3 features (dynamic rendering + Synchronization2, M2 baseline).
    require(features12.hostQueryReset, "hostQueryReset");
    require(features13.dynamicRendering, "dynamicRendering");
    require(features13.synchronization2, "synchronization2");
    require(features13.maintenance4, "maintenance4");
    // Slang lowers `discard` to OpDemoteToHelperInvocation under SPIR-V 1.6 (the alpha-tested
    // foliage pass, 0038:T001); Vulkan 1.3 makes the feature mandatory.
    require(features13.shaderDemoteToHelperInvocation, "shaderDemoteToHelperInvocation");

    if (!all_supported) {
        throw std::runtime_error(
            "Selected GPU is missing one or more required Vulkan 1.2/1.3 features. See log above.");
    }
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
        AURORE_LOG_FATAL(
            "RHI", "Failed to find a suitable GPU with universal queue and required extensions.");
        throw std::runtime_error("Failed to find suitable GPU.");
    }

    VulkanDeviceInfo info{};
    info.physical_device = selected_device;
    vkGetPhysicalDeviceProperties(selected_device, &info.properties);
    info.device_name = info.properties.deviceName;

    const auto extensions = device_extensions(selected_device);
    auto& caps = info.capabilities;
    verify_required_device_features(
        selected_device, caps, supports(extensions, VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME));
    caps.backend = "vulkan";
    caps.shader_format = ShaderFormat::Spirv;
    caps.memory_budget = supports(extensions, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
    caps.unified_memory = has_unified_memory(selected_device);
    caps.max_push_constant_size = info.properties.limits.maxPushConstantsSize;
    caps.uniform_buffer_offset_alignment = info.properties.limits.minUniformBufferOffsetAlignment;
    caps.storage_buffer_offset_alignment = info.properties.limits.minStorageBufferOffsetAlignment;

    VkPhysicalDeviceDescriptorIndexingProperties indexing{};
    indexing.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_PROPERTIES;
    VkPhysicalDeviceProperties2 properties{};
    properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    properties.pNext = &indexing;
    vkGetPhysicalDeviceProperties2(selected_device, &properties);
    const auto descriptor_limit = std::min(indexing.maxPerStageUpdateAfterBindResources,
                                           indexing.maxUpdateAfterBindDescriptorsInAllPools);
    caps.max_bindless_textures =
        std::min({descriptor_limit, indexing.maxDescriptorSetUpdateAfterBindSampledImages,
                  indexing.maxPerStageDescriptorUpdateAfterBindSampledImages});
    caps.max_bindless_storage_buffers =
        std::min({descriptor_limit, indexing.maxDescriptorSetUpdateAfterBindStorageBuffers,
                  indexing.maxPerStageDescriptorUpdateAfterBindStorageBuffers});

    // samplerAnisotropy is optional (ADR-0021 section 3): enabled when supported.
    VkPhysicalDeviceFeatures supported_features{};
    vkGetPhysicalDeviceFeatures(selected_device, &supported_features);
    const bool anisotropy_supported = supported_features.samplerAnisotropy == VK_TRUE;
    info.max_sampler_anisotropy =
        anisotropy_supported ? std::min(16.0F, info.properties.limits.maxSamplerAnisotropy) : 0.0F;
    // The indirect draw features are optional too (ADR-0037 section 8, 0038:T003).
    caps.multi_draw_indirect = supported_features.multiDrawIndirect == VK_TRUE;
    info.draw_indirect_first_instance = supported_features.drawIndirectFirstInstance == VK_TRUE;

    const QueueFamilyIndices indices = find_queue_families(selected_device, surface);
    info.queue_family_index = indices.universal_family.value();
    info.timestamp_valid_bits = indices.timestamp_valid_bits;
    caps.timestamps = info.timestamp_valid_bits != 0;
    caps.async_compute = indices.async_compute_family.has_value();
    info.compute_family_index = indices.async_compute_family.value_or(0);

    AURORE_LOG_INFO("RHI", "Selected GPU: {} (driver {}.{}.{}, API {}.{}.{})", info.device_name,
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
    std::vector queue_create_infos{queue_create_info};
    if (caps.async_compute) {
        queue_create_info.queueFamilyIndex = info.compute_family_index;
        queue_create_infos.push_back(queue_create_info);
    }

    // Vulkan 1.3 features, verified above.
    VkPhysicalDeviceVulkan13Features features13{};
    features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    features13.dynamicRendering = VK_TRUE;
    features13.synchronization2 = VK_TRUE;
    features13.maintenance4 = VK_TRUE; // memory requirements without creating the resource
    features13.shaderDemoteToHelperInvocation = VK_TRUE;

    // Vulkan 1.2 features: Descriptor Indexing (R4) & bufferDeviceAddress (R7),
    // all verified supported above before enabling them here.
    VkPhysicalDeviceVulkan12Features features12{};
    features12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    features12.bufferDeviceAddress = VK_TRUE;
    features12.timelineSemaphore = VK_TRUE;
    features12.hostQueryReset = VK_TRUE; // one timestamp pool serves both queues
    features12.descriptorIndexing = VK_TRUE;
    features12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
    features12.descriptorBindingVariableDescriptorCount = VK_TRUE;
    features12.runtimeDescriptorArray = VK_TRUE;
    features12.descriptorBindingPartiallyBound = VK_TRUE;
    features12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
    features12.descriptorBindingUpdateUnusedWhilePending = VK_TRUE;
    features12.pNext = &features13;

    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &features12;
    features2.features.samplerAnisotropy = anisotropy_supported ? VK_TRUE : VK_FALSE;
    features2.features.multiDrawIndirect = caps.multi_draw_indirect ? VK_TRUE : VK_FALSE;
    features2.features.drawIndirectFirstInstance =
        info.draw_indirect_first_instance ? VK_TRUE : VK_FALSE;

    VkDeviceCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    create_info.pNext = &features2;
    create_info.queueCreateInfoCount = static_cast<uint32_t>(queue_create_infos.size());
    create_info.pQueueCreateInfos = queue_create_infos.data();
    auto enabled_extensions = kRequiredDeviceExtensions;
    if (caps.memory_budget) {
        enabled_extensions.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
    }
    create_info.enabledExtensionCount = static_cast<uint32_t>(enabled_extensions.size());
    create_info.ppEnabledExtensionNames = enabled_extensions.data();

    VK_CHECK(vkCreateDevice(selected_device, &create_info, nullptr, &info.device));
    vkGetDeviceQueue(info.device, info.queue_family_index, 0, &info.graphics_queue);
    if (caps.async_compute) {
        vkGetDeviceQueue(info.device, info.compute_family_index, 0, &info.compute_queue);
    }

    AURORE_LOG_INFO("RHI", "Vulkan logical device created with universal queue family index {}.",
                    info.queue_family_index);

    return info;
}

} // namespace aurore::rhi
