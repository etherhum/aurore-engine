#include "vulkan_device.hpp"

#include <stb_image.h>

namespace aurore::rhi {

std::unique_ptr<Device> Device::create(const DeviceDesc& desc) {
    return std::make_unique<VulkanDevice>(desc);
}

VulkanDevice::VulkanDevice(const DeviceDesc& desc)
    : instance_(desc.enable_validation), current_width_(desc.width), current_height_(desc.height) {
    // 1. If a native window handle is provided, create a temporary surface to check queue
    // presentation support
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
        swapchain_ = std::make_unique<VulkanSwapchain>(
            instance_.handle(), device_info_.physical_device, device_info_.device,
            desc.native_window_handle, desc.width, desc.height);
    }

    // 4. Create Frame Context (per-frame synchronization)
    frame_context_ =
        std::make_unique<VulkanFrameContext>(device_info_.device, device_info_.queue_family_index);

    // 5. Create Resource Manager (VMA-backed)
    resources_ = std::make_unique<VulkanResourceManager>(
        instance_.handle(), device_info_.physical_device, device_info_.device);

    // 6. Create the global bindless descriptor set (T003, R4), extended
    // by spec 0006 T005 with a material parameter storage buffer (needs
    // resources_'s VmaAllocator, hence created after step 5).
    bindless_ =
        std::make_unique<VulkanBindlessDescriptors>(device_info_.device, resources_->allocator());

    // 7. Create Pipeline Manager (pipeline layouts include the bindless
    // descriptor set layout, see vulkan_pipeline.cpp).
    pipelines_ = std::make_unique<VulkanPipelineManager>(device_info_.device, bindless_->layout());

    // 7.5. Create the engine's single shadow map depth image array
    // (spec 0009 T009) and bind it to kShadowMapArrayDescriptorBinding
    // immediately — needs resources_ (step 5) and bindless_ (step 6).
    // Sized via VulkanBindlessDescriptors::kCascadeCount/
    // kShadowMapResolution, the same constants that class used to size
    // the shadow cascade storage buffer above, so the image array and
    // its per-cascade data buffer always agree on capacity.
    {
        ImageDesc shadow_map_desc{};
        shadow_map_desc.width = VulkanBindlessDescriptors::kShadowMapResolution;
        shadow_map_desc.height = VulkanBindlessDescriptors::kShadowMapResolution;
        shadow_map_desc.format = Format::D32_SFLOAT;
        shadow_map_desc.usage = ImageUsage::DepthStencilAttachment | ImageUsage::Sampled;
        shadow_map_desc.memory = MemoryUsage::GpuOnly;
        shadow_map_desc.array_layers = VulkanBindlessDescriptors::kCascadeCount;
        shadow_map_image_ = resources_->create_image(shadow_map_desc);
        bindless_->write_shadow_map_array(resources_->get_image_view(shadow_map_image_));

        AURORE_LOG_INFO("RHI", "Shadow map depth image array created ({} layers, {}x{}) and bound.",
                        VulkanBindlessDescriptors::kCascadeCount,
                        VulkanBindlessDescriptors::kShadowMapResolution,
                        VulkanBindlessDescriptors::kShadowMapResolution);
    }

    // 8. Create the deferred-deletion queue (spec 0004, resolves
    // TD-0002). frames_to_wait = kMaxFramesInFlight: by the time a
    // resource's eligible frame is reached, every frame slot that
    // could still have a command buffer referencing it has already
    // had its in-flight fence waited on (see advance_frame_and_flush()
    // call site in render_frame()).
    deletion_queue_ =
        std::make_unique<DeferredDeletionQueue>(VulkanFrameContext::kMaxFramesInFlight);

    AURORE_LOG_INFO("RHI", "VulkanDevice successfully initialized.");
}

VulkanDevice::~VulkanDevice() {
    wait_idle();

    pipelines_.reset();
    bindless_.reset();
    if (resources_ && shadow_map_image_.valid()) {
        resources_->destroy_image(shadow_map_image_);
        shadow_map_image_ = ImageHandle{};
    }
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
        // No GPU work is in flight anymore at this point, so it is
        // safe to run every remaining scheduled destruction
        // unconditionally (spec 0004 R5) instead of waiting for their
        // eligible frame.
        deletion_queue_->flush_all();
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
    // Rerouted through the deferred-deletion queue (spec 0004, resolves
    // TD-0002): the buffer may still be referenced by an in-flight
    // command buffer, so it must not be destroyed immediately.
    deletion_queue_->schedule(
        [resources = resources_.get(), buffer]() { resources->destroy_buffer(buffer); });
}

ImageHandle VulkanDevice::create_image(const ImageDesc& desc) {
    return resources_->create_image(desc);
}

void VulkanDevice::destroy_image(ImageHandle image) {
    // Rerouted through the deferred-deletion queue for the same reason
    // as destroy_buffer(). Not explicitly named in spec 0004's R1
    // (which calls out Texture/BufferHandle/PipelineHandle), but the
    // same in-flight-usage hazard applies identically to a plain
    // ImageHandle (e.g. samples/textured_mesh_demo's depth buffer,
    // recreated via destroy_image()+create_image() on window resize
    // while frames may still be in flight) — see report for rationale.
    deletion_queue_->schedule(
        [resources = resources_.get(), image]() { resources->destroy_image(image); });
}

PipelineHandle VulkanDevice::create_graphics_pipeline(const GraphicsPipelineDesc& desc) {
    GraphicsPipelineDesc final_desc = desc;
    if (!final_desc.depth_only && final_desc.color_attachment_format == Format::Undefined &&
        swapchain_) {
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

PipelineHandle VulkanDevice::create_compute_pipeline(const ComputePipelineDesc& desc) {
    return pipelines_->create_compute_pipeline(desc);
}

void VulkanDevice::destroy_pipeline(PipelineHandle pipeline) {
    // Rerouted through the deferred-deletion queue for the same reason
    // as destroy_buffer().
    deletion_queue_->schedule(
        [pipelines = pipelines_.get(), pipeline]() { pipelines->destroy_pipeline(pipeline); });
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
    stbi_uc* pixels =
        stbi_load(path.string().c_str(), &width, &height, &source_channels, STBI_rgb_alpha);
    if (pixels == nullptr) {
        AURORE_LOG_FATAL("RHI", "Failed to load texture '{}': {}", path.string(),
                         stbi_failure_reason());
        return Texture{};
    }

    const std::size_t size = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    const ImageHandle image = resources_->create_texture_image(
        static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), pixels, size,
        device_info_.graphics_queue, device_info_.queue_family_index);

    stbi_image_free(pixels);

    const std::uint32_t slot = bindless_->allocate_slot();
    bindless_->write_texture(slot, resources_->get_image_view(image), resources_->sampler());

    AURORE_LOG_INFO("RHI", "Loaded texture '{}' ({}x{}) into bindless slot {}.", path.string(),
                    width, height, slot);

    return Texture{.image = image, .bindless_index = slot};
}

void VulkanDevice::destroy_texture(Texture texture) {
    // Rerouted through the deferred-deletion queue (spec 0004 R1/R3):
    // both the bindless slot free and the image destruction must
    // happen together, in the SAME deferred callback, so that the
    // slot cannot be reallocated to a new texture while the GPU might
    // still be reading the old image through that slot index.
    deletion_queue_->schedule(
        [bindless = bindless_.get(), resources = resources_.get(), texture]() {
            if (texture.bindless_index != kInvalidBindlessIndex) {
                bindless->free_slot(texture.bindless_index);
            }
            resources->destroy_image(texture.image);
        });
}

std::uint32_t VulkanDevice::create_material(const void* data, std::size_t size) {
    const std::uint32_t slot = bindless_->allocate_material_slot();
    bindless_->write_material(slot, data, size);
    return slot;
}

void VulkanDevice::update_material(std::uint32_t material_index, const void* data,
                                   std::size_t size) {
    bindless_->write_material(material_index, data, size);
}

void VulkanDevice::destroy_material(std::uint32_t material_index) {
    // Deferred for the same reason as destroy_texture (spec 0006 R4):
    // the slot must not be reallocated to a new material while an
    // in-flight command buffer may still read the old data through
    // that material_index.
    deletion_queue_->schedule([bindless = bindless_.get(), material_index]() {
        bindless->free_material_slot(material_index);
    });
}

void VulkanDevice::update_lights(const void* data, std::uint32_t light_count) {
    bindless_->write_lights(data, light_count);
}

void VulkanDevice::bind_shadow_map_array(ImageHandle image) {
    bindless_->write_shadow_map_array(resources_->get_image_view(image));
}

void VulkanDevice::update_shadow_cascades(const void* data, std::uint32_t cascade_count) {
    bindless_->write_shadow_cascades(data, cascade_count);
}

bool VulkanDevice::render_frame(const std::function<void(CommandList&)>& record_commands) {
    if (!swapchain_ || current_width_ <= 0 || current_height_ <= 0) {
        return false;
    }

    if (swapchain_needs_recreation_) {
        resize_swapchain(current_width_, current_height_);
    }

    frame_context_->wait_and_reset_in_flight_fence();

    // Safe point: this frame slot's in-flight fence has just been
    // waited on, so any resource scheduled for deletion far enough in
    // the past is now guaranteed to no longer be referenced by any
    // in-flight command buffer.
    deletion_queue_->advance_frame_and_flush();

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
