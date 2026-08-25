#include "vulkan_device.hpp"

#include <stb_image.h>

namespace aurore::rhi {

std::unique_ptr<Device> Device::create(const DeviceDesc& desc) {
    return std::make_unique<VulkanDevice>(desc);
}

VulkanDevice::VulkanDevice(const DeviceDesc& desc)
    : instance_(desc.enable_validation),
      current_width_(desc.width),
      current_height_(desc.height) {
    // 1. If a native window handle is provided, create a temporary surface to check queue presentation support
    VkSurfaceKHR temp_surface = VK_NULL_HANDLE;
    if (desc.native_window_handle != nullptr) {
        VkWin32SurfaceCreateInfoKHR surface_create_info{};
        surface_create_info.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
        surface_create_info.hwnd = static_cast<HWND>(desc.native_window_handle);
        surface_create_info.hinstance = GetModuleHandleW(nullptr);
        VK_CHECK(vkCreateWin32SurfaceKHR(instance_.handle(), &surface_create_info, nullptr,
                                        &temp_surface));
    }

    // 2. Select physical device & create logical device + queue
    device_info_ = VulkanDeviceSelection::create_device(instance_.handle(), temp_surface);

    if (temp_surface != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance_.handle(), temp_surface, nullptr);
    }

    // 3. Create Swapchain
    if (desc.native_window_handle != nullptr) {
        swapchain_ = std::make_unique<VulkanSwapchain>(instance_.handle(), device_info_.physical_device,
                                                      device_info_.device, desc.native_window_handle,
                                                      desc.width, desc.height);
    }

    // 4. Create Frame Context (per-frame synchronization)
    frame_context_ =
        std::make_unique<VulkanFrameContext>(device_info_.device, device_info_.queue_family_index);

    // 5. Create Resource Manager (VMA-backed)
    resources_ = std::make_unique<VulkanResourceManager>(instance_.handle(),
                                                         device_info_.physical_device,
                                                         device_info_.device);

    // 6. Create the global bindless descriptor set (T003, R4).
    bindless_ = std::make_unique<VulkanBindlessDescriptors>(device_info_.device);

    // 7. Create Pipeline Manager (pipeline layouts include the bindless
    // descriptor set layout, see vulkan_pipeline.cpp).
    pipelines_ = std::make_unique<VulkanPipelineManager>(device_info_.device, bindless_->layout());

    AURORE_LOG_INFO("RHI", "VulkanDevice successfully initialized.");
}

VulkanDevice::~VulkanDevice() {
    wait_idle();

    pipelines_.reset();
    bindless_.reset();
    resources_.reset();
    frame_context_.reset();
    swapchain_.reset();

    if (device_info_.device != VK_NULL_HANDLE) {
        vkDestroyDevice(device_info_.device, nullptr);
        device_info_.device = VK_NULL_HANDLE;
        AURORE_LOG_INFO("RHI", "Vulkan logical device destroyed.");
    }
}

void VulkanDevice::wait_idle() {
    if (device_info_.device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_info_.device);
    }
}

void VulkanDevice::resize_swapchain(int width, int height) {
    current_width_ = width;
    current_height_ = height;
    if (swapchain_ && width > 0 && height > 0) {
        swapchain_->recreate(width, height);
        swapchain_needs_recreation_ = false;
    }
}

BufferHandle VulkanDevice::create_buffer(const BufferDesc& desc) {
    return resources_->create_buffer(desc);
}

void VulkanDevice::destroy_buffer(BufferHandle buffer) {
    resources_->destroy_buffer(buffer);
}

ImageHandle VulkanDevice::create_image(const ImageDesc& desc) {
    return resources_->create_image(desc);
}

void VulkanDevice::destroy_image(ImageHandle image) {
    resources_->destroy_image(image);
}

PipelineHandle VulkanDevice::create_graphics_pipeline(const GraphicsPipelineDesc& desc) {
    GraphicsPipelineDesc final_desc = desc;
    if (final_desc.color_attachment_format == Format::Undefined && swapchain_) {
        // Default to swapchain format
        if (swapchain_->format() == VK_FORMAT_B8G8R8A8_SRGB) {
            final_desc.color_attachment_format = Format::B8G8R8A8_SRGB;
        } else if (swapchain_->format() == VK_FORMAT_R8G8B8A8_SRGB) {
            final_desc.color_attachment_format = Format::R8G8B8A8_SRGB;
        } else {
            final_desc.color_attachment_format = Format::B8G8R8A8_UNORM;
        }
    }
    return pipelines_->create_graphics_pipeline(final_desc);
}

void VulkanDevice::destroy_pipeline(PipelineHandle pipeline) {
    pipelines_->destroy_pipeline(pipeline);
}

void VulkanDevice::upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                                      std::size_t size) {
    resources_->upload_buffer_data(buffer, offset, data, size, device_info_.graphics_queue,
                                   device_info_.queue_family_index);
}

Texture VulkanDevice::create_texture_from_file(const std::filesystem::path& path) {
    int width = 0;
    int height = 0;
    int source_channels = 0;
    stbi_uc* pixels = stbi_load(path.string().c_str(), &width, &height, &source_channels, STBI_rgb_alpha);
    if (pixels == nullptr) {
        AURORE_LOG_FATAL("RHI", "Failed to load texture '{}': {}", path.string(), stbi_failure_reason());
        return Texture{};
    }

    const std::size_t size = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    const ImageHandle image = resources_->create_texture_image(
        static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), pixels, size,
        device_info_.graphics_queue, device_info_.queue_family_index);

    stbi_image_free(pixels);

    const std::uint32_t slot = bindless_->allocate_slot();
    bindless_->write_texture(slot, resources_->get_image_view(image), resources_->sampler());

    AURORE_LOG_INFO("RHI", "Loaded texture '{}' ({}x{}) into bindless slot {}.", path.string(), width,
                    height, slot);

    return Texture{.image = image, .bindless_index = slot};
}

void VulkanDevice::destroy_texture(Texture texture) {
    if (texture.bindless_index != kInvalidBindlessIndex) {
        bindless_->free_slot(texture.bindless_index);
    }
    resources_->destroy_image(texture.image);
}

bool VulkanDevice::render_frame(const std::function<void(CommandList&)>& record_commands) {
    if (!swapchain_ || current_width_ <= 0 || current_height_ <= 0) {
        return false;
    }

    if (swapchain_needs_recreation_) {
        resize_swapchain(current_width_, current_height_);
    }

    frame_context_->wait_and_reset_in_flight_fence();

    auto& frame = frame_context_->current_frame();

    uint32_t image_index = 0;
    VkResult result = swapchain_->acquire_next_image(frame.image_available_semaphore,
                                                     VK_NULL_HANDLE, image_index);
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        resize_swapchain(current_width_, current_height_);
        return false;
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        VK_CHECK(result);
    }

    VK_CHECK(vkResetCommandBuffer(frame.command_buffer, 0));

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VK_CHECK(vkBeginCommandBuffer(frame.command_buffer, &begin_info));

    VulkanCommandList cmd_list(frame.command_buffer, swapchain_->image(image_index),
                               swapchain_->image_view(image_index), swapchain_->extent(),
                               *resources_, *pipelines_, bindless_->set());

    // Transition swapchain image: Undefined -> ColorAttachmentWrite
    cmd_list.transition_swapchain_image({
        .before = ResourceState::Undefined,
        .after = ResourceState::ColorAttachmentWrite,
    });

    if (record_commands) {
        record_commands(cmd_list);
    }

    // Transition swapchain image: ColorAttachmentWrite -> PresentSrc
    cmd_list.transition_swapchain_image({
        .before = ResourceState::ColorAttachmentWrite,
        .after = ResourceState::PresentSrc,
    });

    VK_CHECK(vkEndCommandBuffer(frame.command_buffer));

    VkPipelineStageFlags wait_stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    const VkSemaphore render_finished_sem = swapchain_->render_finished_semaphore(image_index);

    VkSubmitInfo submit_info{};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.waitSemaphoreCount = 1;
    submit_info.pWaitSemaphores = &frame.image_available_semaphore;
    submit_info.pWaitDstStageMask = &wait_stages;
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &frame.command_buffer;
    submit_info.signalSemaphoreCount = 1;
    submit_info.pSignalSemaphores = &render_finished_sem;

    VK_CHECK(vkQueueSubmit(device_info_.graphics_queue, 1, &submit_info, frame.in_flight_fence));

    result = swapchain_->present(device_info_.graphics_queue, image_index, render_finished_sem);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        swapchain_needs_recreation_ = true;
    } else if (result != VK_SUCCESS) {
        VK_CHECK(result);
    }

    frame_context_->advance_frame();
    return true;
}

} // namespace aurore::rhi
