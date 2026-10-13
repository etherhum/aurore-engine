#pragma once

#include <vector>

#include "vulkan_common.hpp"

namespace aurore::rhi {

class VulkanInstance {
public:
    explicit VulkanInstance(bool enable_validation);
    ~VulkanInstance();

    VulkanInstance(const VulkanInstance&) = delete;
    VulkanInstance& operator=(const VulkanInstance&) = delete;
    VulkanInstance(VulkanInstance&& other) noexcept;
    VulkanInstance& operator=(VulkanInstance&& other) noexcept;

    [[nodiscard]] VkInstance handle() const noexcept {
        return instance_;
    }
    [[nodiscard]] bool validation_enabled() const noexcept {
        return validation_enabled_;
    }

private:
    void setup_debug_messenger();
    void destroy_debug_messenger();

    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debug_messenger_ = VK_NULL_HANDLE;
    bool validation_enabled_ = false;
};

} // namespace aurore::rhi
