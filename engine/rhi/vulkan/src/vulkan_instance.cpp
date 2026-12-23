#include "vulkan_instance.hpp"

#include <aurore/rhi/device.hpp>

#include <cstring>
#include <vector>

namespace aurore::rhi {

namespace {

constexpr const char* kValidationLayerName = "VK_LAYER_KHRONOS_validation";

bool has_debug_utils() {
    std::uint32_t count = 0;
    VK_CHECK(vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr));
    std::vector<VkExtensionProperties> extensions(count);
    VK_CHECK(vkEnumerateInstanceExtensionProperties(nullptr, &count, extensions.data()));
    for (const auto& extension : extensions) {
        if (std::strcmp(extension.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME) == 0) {
            return true;
        }
    }
    return false;
}

VKAPI_ATTR VkBool32 VKAPI_CALL debug_callback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity, VkDebugUtilsMessageTypeFlagsEXT /*type*/,
    const VkDebugUtilsMessengerCallbackDataEXT* callback_data, void* /*user_data*/) {
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        AURORE_LOG_ERROR(kValidationLogCategory, "{}", callback_data->pMessage);
    } else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        AURORE_LOG_WARN(kValidationLogCategory, "{}", callback_data->pMessage);
    } else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT) {
        AURORE_LOG_INFO(kValidationLogCategory, "{}", callback_data->pMessage);
    } else {
        AURORE_LOG_TRACE(kValidationLogCategory, "{}", callback_data->pMessage);
    }
    return VK_FALSE;
}

bool check_validation_layer_support() {
    uint32_t layer_count = 0;
    vkEnumerateInstanceLayerProperties(&layer_count, nullptr);
    std::vector<VkLayerProperties> available_layers(layer_count);
    vkEnumerateInstanceLayerProperties(&layer_count, available_layers.data());

    for (const auto& layer : available_layers) {
        if (std::strcmp(kValidationLayerName, layer.layerName) == 0) {
            return true;
        }
    }
    return false;
}

} // namespace

VulkanInstance::VulkanInstance(bool enable_validation) {
    validation_enabled_ = enable_validation && check_validation_layer_support();
    if (enable_validation && !validation_enabled_) {
        AURORE_LOG_WARN("RHI",
                        "Validation layers requested but VK_LAYER_KHRONOS_validation not found.");
    }

    VkApplicationInfo app_info{};
    app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app_info.pApplicationName = "Aurore Engine";
    app_info.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    app_info.pEngineName = "Aurore";
    app_info.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    app_info.apiVersion = VK_API_VERSION_1_3;

    std::vector<const char*> extensions = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
    };

    // RenderDoc labels are useful in builds without the validation layer too.
    if (validation_enabled_ || has_debug_utils()) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    std::vector<const char*> layers;
    if (validation_enabled_) {
        layers.push_back(kValidationLayerName);
    }

    VkInstanceCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    create_info.pApplicationInfo = &app_info;
    create_info.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    create_info.ppEnabledExtensionNames = extensions.data();
    create_info.enabledLayerCount = static_cast<uint32_t>(layers.size());
    create_info.ppEnabledLayerNames = layers.data();

    // Enable validation features (synchronization validation) if validation is active
    VkValidationFeaturesEXT validation_features{};
    VkValidationFeatureEnableEXT enables[] = {
        VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT,
    };

    if (validation_enabled_) {
        validation_features.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT;
        validation_features.enabledValidationFeatureCount =
            static_cast<uint32_t>(std::size(enables));
        validation_features.pEnabledValidationFeatures = enables;
        create_info.pNext = &validation_features;
    }

    VK_CHECK(vkCreateInstance(&create_info, nullptr, &instance_));
    AURORE_LOG_INFO("RHI", "Vulkan instance created (Vulkan 1.3/1.4 baseline, validation={})",
                    validation_enabled_);

    if (validation_enabled_) {
        setup_debug_messenger();
    }
}

VulkanInstance::~VulkanInstance() {
    destroy_debug_messenger();
    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
        AURORE_LOG_INFO("RHI", "Vulkan instance destroyed.");
    }
}

VulkanInstance::VulkanInstance(VulkanInstance&& other) noexcept
    : instance_(other.instance_), debug_messenger_(other.debug_messenger_),
      validation_enabled_(other.validation_enabled_) {
    other.instance_ = VK_NULL_HANDLE;
    other.debug_messenger_ = VK_NULL_HANDLE;
    other.validation_enabled_ = false;
}

VulkanInstance& VulkanInstance::operator=(VulkanInstance&& other) noexcept {
    if (this != &other) {
        destroy_debug_messenger();
        if (instance_ != VK_NULL_HANDLE) {
            vkDestroyInstance(instance_, nullptr);
        }
        instance_ = other.instance_;
        debug_messenger_ = other.debug_messenger_;
        validation_enabled_ = other.validation_enabled_;
        other.instance_ = VK_NULL_HANDLE;
        other.debug_messenger_ = VK_NULL_HANDLE;
        other.validation_enabled_ = false;
    }
    return *this;
}

void VulkanInstance::setup_debug_messenger() {
    auto func = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"));
    if (func == nullptr) {
        AURORE_LOG_WARN("RHI", "vkCreateDebugUtilsMessengerEXT not found.");
        return;
    }

    VkDebugUtilsMessengerCreateInfoEXT create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    create_info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                  VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    create_info.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                              VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                              VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    create_info.pfnUserCallback = debug_callback;

    if (func(instance_, &create_info, nullptr, &debug_messenger_) != VK_SUCCESS) {
        AURORE_LOG_WARN("RHI", "Failed to create debug utils messenger.");
    }
}

void VulkanInstance::destroy_debug_messenger() {
    if (debug_messenger_ != VK_NULL_HANDLE && instance_ != VK_NULL_HANDLE) {
        auto func = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
        if (func != nullptr) {
            func(instance_, debug_messenger_, nullptr);
        }
        debug_messenger_ = VK_NULL_HANDLE;
    }
}

} // namespace aurore::rhi
