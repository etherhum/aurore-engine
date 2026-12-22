#include "vulkan_swapchain.hpp"

#include <algorithm>
#include <stdexcept>

namespace aurore::rhi {

namespace {

VkSurfaceFormatKHR
choose_swapchain_surface_format(const std::vector<VkSurfaceFormatKHR>& available_formats) {
    for (const auto& format : available_formats) {
        if (format.format == VK_FORMAT_B8G8R8A8_SRGB &&
            format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            return format;
        }
    }
    for (const auto& format : available_formats) {
        if (format.format == VK_FORMAT_R8G8B8A8_SRGB &&
            format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            return format;
        }
    }
    return available_formats[0];
}

VkPresentModeKHR
choose_swapchain_present_mode(const std::vector<VkPresentModeKHR>& available_modes) {
    for (const auto& mode : available_modes) {
        if (mode == VK_PRESENT_MODE_MAILBOX_KHR) {
            return mode;
        }
    }
    // FIFO is guaranteed to be available by the Vulkan spec
    return VK_PRESENT_MODE_FIFO_KHR;
}

VkExtent2D choose_swapchain_extent(const VkSurfaceCapabilitiesKHR& capabilities, int width,
                                   int height) {
    if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
        return capabilities.currentExtent;
    }

    VkExtent2D actual_extent = {
        static_cast<uint32_t>(width),
        static_cast<uint32_t>(height),
    };

    actual_extent.width = std::clamp(actual_extent.width, capabilities.minImageExtent.width,
                                     capabilities.maxImageExtent.width);
    actual_extent.height = std::clamp(actual_extent.height, capabilities.minImageExtent.height,
                                      capabilities.maxImageExtent.height);

    return actual_extent;
}

} // namespace

VulkanSwapchain::VulkanSwapchain(VkInstance instance, VkPhysicalDevice physical_device,
                                 VkDevice device, const platform::NativeWindow& window, int width,
                                 int height)
    : instance_(instance), physical_device_(physical_device), device_(device) {
    create_surface(window);
    create_swapchain_and_views(width, height);
}

VulkanSwapchain::~VulkanSwapchain() {
    cleanup_swapchain_and_views();
    if (surface_ != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
        surface_ = VK_NULL_HANDLE;
    }
}

VulkanSwapchain::VulkanSwapchain(VulkanSwapchain&& other) noexcept
    : instance_(other.instance_), physical_device_(other.physical_device_), device_(other.device_),
      surface_(other.surface_), swapchain_(other.swapchain_), format_(other.format_),
      color_space_(other.color_space_), extent_(other.extent_), images_(std::move(other.images_)),
      image_views_(std::move(other.image_views_)) {
    other.surface_ = VK_NULL_HANDLE;
    other.swapchain_ = VK_NULL_HANDLE;
}

VulkanSwapchain& VulkanSwapchain::operator=(VulkanSwapchain&& other) noexcept {
    if (this != &other) {
        cleanup_swapchain_and_views();
        if (surface_ != VK_NULL_HANDLE) {
            vkDestroySurfaceKHR(instance_, surface_, nullptr);
        }

        instance_ = other.instance_;
        physical_device_ = other.physical_device_;
        device_ = other.device_;
        surface_ = other.surface_;
        swapchain_ = other.swapchain_;
        format_ = other.format_;
        color_space_ = other.color_space_;
        extent_ = other.extent_;
        images_ = std::move(other.images_);
        image_views_ = std::move(other.image_views_);

        other.surface_ = VK_NULL_HANDLE;
        other.swapchain_ = VK_NULL_HANDLE;
    }
    return *this;
}

VkSurfaceKHR create_window_surface(VkInstance instance, const platform::NativeWindow& window) {
    if (window.kind != platform::NativeWindowKind::Win32 || !window.valid()) {
        throw std::invalid_argument("Vulkan backend: the native window is not a Win32 window");
    }
    VkWin32SurfaceCreateInfoKHR surface_create_info{};
    surface_create_info.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    surface_create_info.hwnd = static_cast<HWND>(window.window);
    surface_create_info.hinstance = window.instance != nullptr
                                        ? static_cast<HINSTANCE>(window.instance)
                                        : GetModuleHandleW(nullptr);

    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VK_CHECK(vkCreateWin32SurfaceKHR(instance, &surface_create_info, nullptr, &surface));
    return surface;
}

void VulkanSwapchain::create_surface(const platform::NativeWindow& window) {
    surface_ = create_window_surface(instance_, window);
    AURORE_LOG_INFO("RHI", "Win32 Vulkan surface created.");
}

void VulkanSwapchain::create_swapchain_and_views(int width, int height) {
    VkSurfaceCapabilitiesKHR capabilities;
    VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_device_, surface_, &capabilities));

    uint32_t format_count = 0;
    VK_CHECK(
        vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device_, surface_, &format_count, nullptr));
    std::vector<VkSurfaceFormatKHR> formats(format_count);
    VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device_, surface_, &format_count,
                                                  formats.data()));

    uint32_t present_mode_count = 0;
    VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical_device_, surface_,
                                                       &present_mode_count, nullptr));
    std::vector<VkPresentModeKHR> present_modes(present_mode_count);
    VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical_device_, surface_,
                                                       &present_mode_count, present_modes.data()));

    const VkSurfaceFormatKHR surface_format = choose_swapchain_surface_format(formats);
    const VkPresentModeKHR present_mode = choose_swapchain_present_mode(present_modes);
    extent_ = choose_swapchain_extent(capabilities, width, height);
    format_ = surface_format.format;
    color_space_ = surface_format.colorSpace;

    uint32_t image_count = capabilities.minImageCount + 1;
    if (capabilities.maxImageCount > 0 && image_count > capabilities.maxImageCount) {
        image_count = capabilities.maxImageCount;
    }

    VkSwapchainCreateInfoKHR create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    create_info.surface = surface_;
    create_info.minImageCount = image_count;
    create_info.imageFormat = format_;
    create_info.imageColorSpace = color_space_;
    create_info.imageExtent = extent_;
    create_info.imageArrayLayers = 1;
    create_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    create_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    create_info.preTransform = capabilities.currentTransform;
    create_info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    create_info.presentMode = present_mode;
    create_info.clipped = VK_TRUE;
    create_info.oldSwapchain = swapchain_;

    VkSwapchainKHR new_swapchain = VK_NULL_HANDLE;
    VK_CHECK(vkCreateSwapchainKHR(device_, &create_info, nullptr, &new_swapchain));

    if (swapchain_ != VK_NULL_HANDLE) {
        cleanup_swapchain_and_views();
    }
    swapchain_ = new_swapchain;

    uint32_t actual_image_count = 0;
    VK_CHECK(vkGetSwapchainImagesKHR(device_, swapchain_, &actual_image_count, nullptr));
    images_.resize(actual_image_count);
    VK_CHECK(vkGetSwapchainImagesKHR(device_, swapchain_, &actual_image_count, images_.data()));

    image_views_.resize(actual_image_count);
    for (size_t i = 0; i < images_.size(); ++i) {
        VkImageViewCreateInfo view_info{};
        view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view_info.image = images_[i];
        view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view_info.format = format_;
        view_info.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        view_info.subresourceRange.baseMipLevel = 0;
        view_info.subresourceRange.levelCount = 1;
        view_info.subresourceRange.baseArrayLayer = 0;
        view_info.subresourceRange.layerCount = 1;

        VK_CHECK(vkCreateImageView(device_, &view_info, nullptr, &image_views_[i]));
    }

    render_finished_semaphores_.resize(actual_image_count);
    VkSemaphoreCreateInfo semaphore_info{};
    semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    for (size_t i = 0; i < actual_image_count; ++i) {
        VK_CHECK(
            vkCreateSemaphore(device_, &semaphore_info, nullptr, &render_finished_semaphores_[i]));
    }

    AURORE_LOG_INFO("RHI", "Vulkan swapchain created (extent={}x{}, images={}, format={})",
                    extent_.width, extent_.height, images_.size(), static_cast<int>(format_));
}

void VulkanSwapchain::cleanup_swapchain_and_views() {
    for (auto sem : render_finished_semaphores_) {
        if (sem != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, sem, nullptr);
        }
    }
    render_finished_semaphores_.clear();

    for (auto view : image_views_) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, view, nullptr);
        }
    }
    image_views_.clear();
    images_.clear();

    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
        swapchain_ = VK_NULL_HANDLE;
    }
}

bool VulkanSwapchain::recreate(int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    // A minimized window reports a zero surface extent (KI-0015). Creating a swapchain
    // from it is invalid, so keep the existing one and report that nothing was recreated;
    // the device keeps its needs-recreation state and retries once the surface has a
    // real extent again.
    VkSurfaceCapabilitiesKHR capabilities;
    VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_device_, surface_, &capabilities));
    if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max() &&
        (capabilities.currentExtent.width == 0 || capabilities.currentExtent.height == 0)) {
        return false;
    }
    vkDeviceWaitIdle(device_);
    create_swapchain_and_views(width, height);
    return true;
}

VkResult VulkanSwapchain::acquire_next_image(VkSemaphore semaphore, VkFence fence,
                                             uint32_t& image_index) {
    return vkAcquireNextImageKHR(device_, swapchain_, std::numeric_limits<uint64_t>::max(),
                                 semaphore, fence, &image_index);
}

VkResult VulkanSwapchain::present(VkQueue queue, uint32_t image_index, VkSemaphore wait_semaphore) {
    VkPresentInfoKHR present_info{};
    present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present_info.waitSemaphoreCount = 1;
    present_info.pWaitSemaphores = &wait_semaphore;
    present_info.swapchainCount = 1;
    present_info.pSwapchains = &swapchain_;
    present_info.pImageIndices = &image_index;

    return vkQueuePresentKHR(queue, &present_info);
}

} // namespace aurore::rhi
