#pragma once

#include <aurore/platform/native_window.hpp>

#include <cstdint>
#include <vector>

#include "vulkan_common.hpp"

namespace aurore::rhi {

// Creates a presentation surface for a borrowed native window. Only Win32 windows are
// supported; any other kind throws std::invalid_argument. The caller destroys the surface.
[[nodiscard]] VkSurfaceKHR create_window_surface(VkInstance instance,
                                                 const platform::NativeWindow& window);

class VulkanSwapchain {
public:
    VulkanSwapchain(VkInstance instance, VkPhysicalDevice physical_device, VkDevice device,
                    const platform::NativeWindow& window, int width, int height);
    ~VulkanSwapchain();

    VulkanSwapchain(const VulkanSwapchain&) = delete;
    VulkanSwapchain& operator=(const VulkanSwapchain&) = delete;
    VulkanSwapchain(VulkanSwapchain&& other) noexcept;
    VulkanSwapchain& operator=(VulkanSwapchain&& other) noexcept;

    // Returns whether a new swapchain was created; false (existing one kept) for a
    // non-positive size or a zero-extent surface such as a minimized window.
    [[nodiscard]] bool recreate(int width, int height);

    [[nodiscard]] VkResult acquire_next_image(VkSemaphore semaphore, VkFence fence,
                                              uint32_t& image_index);
    [[nodiscard]] VkResult present(VkQueue queue, uint32_t image_index, VkSemaphore wait_semaphore);

    [[nodiscard]] VkSurfaceKHR surface() const noexcept {
        return surface_;
    }
    [[nodiscard]] VkSwapchainKHR handle() const noexcept {
        return swapchain_;
    }
    [[nodiscard]] VkFormat format() const noexcept {
        return format_;
    }
    [[nodiscard]] VkExtent2D extent() const noexcept {
        return extent_;
    }
    [[nodiscard]] uint32_t image_count() const noexcept {
        return static_cast<uint32_t>(images_.size());
    }
    [[nodiscard]] VkImage image(uint32_t index) const noexcept {
        return images_[index];
    }
    [[nodiscard]] VkImageView image_view(uint32_t index) const noexcept {
        return image_views_[index];
    }
    [[nodiscard]] VkSemaphore render_finished_semaphore(uint32_t index) const noexcept {
        return render_finished_semaphores_[index];
    }

private:
    void create_surface(const platform::NativeWindow& window);
    void create_swapchain_and_views(int width, int height);
    void cleanup_swapchain_and_views();

    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;

    VkFormat format_ = VK_FORMAT_UNDEFINED;
    VkColorSpaceKHR color_space_ = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    VkExtent2D extent_{};
    std::vector<VkImage> images_;
    std::vector<VkImageView> image_views_;
    std::vector<VkSemaphore> render_finished_semaphores_;
};

} // namespace aurore::rhi
