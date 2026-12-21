#include "vulkan_device.hpp"

#include <aurore/core/utf8.hpp>

#include <cstring>
#include <stb_image.h>

#include "vulkan_readback.hpp"

namespace aurore::rhi {

std::unique_ptr<Device> Device::create(const DeviceDesc& desc) {
    return std::make_unique<VulkanDevice>(desc);
}

MemoryBudget VulkanDevice::memory_budget() const {
    const auto allocator = resources_->allocator();
    const VkPhysicalDeviceMemoryProperties* properties = nullptr;
    vmaGetMemoryProperties(allocator, &properties);
    std::array<VmaBudget, VK_MAX_MEMORY_HEAPS> heaps{};
    vmaGetHeapBudgets(allocator, heaps.data());
    MemoryBudget result{};
    for (std::uint32_t i = 0; i < properties->memoryHeapCount; ++i) {
        if ((properties->memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0) {
            result.usage_bytes += heaps[i].usage;
            result.budget_bytes += heaps[i].budget;
        }
    }
    return result;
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
    frame_context_ = std::make_unique<VulkanFrameContext>(device_info_.device);
    frame_commands_ = std::make_unique<VulkanFrameCommands>(device_info_);
    timings_ = std::make_unique<VulkanTimings>(instance_.handle(), device_info_);

    // 5. Create Resource Manager (VMA-backed)
    resources_ = std::make_unique<VulkanResourceManager>(
        instance_.handle(), device_info_.physical_device, device_info_.device,
        device_info_.max_sampler_anisotropy, capabilities().memory_budget);
    uploads_ = std::make_unique<VulkanUploadService>(
        device_info_.device, device_info_.graphics_queue, device_info_.queue_family_index,
        resources_->allocator(), device_info_.properties.limits.optimalBufferCopyOffsetAlignment);
    const auto& caps = capabilities();
    resources_->set_multi_draw_indirect(caps.multi_draw_indirect);
    if (caps.async_compute) {
        resources_->share_queue_families(device_info_.queue_family_index,
                                         device_info_.compute_family_index);
    }
    const auto budget = memory_budget();
    AURORE_LOG_INFO("RHI",
                    "Capabilities: backend={} shader={} frames={} push_bytes={} "
                    "uniform_alignment={} storage_alignment={} bindless_textures={} "
                    "bindless_storage_buffers={} multi_draw_indirect={} indirect_count={} "
                    "timestamps={} async_compute={} unified_memory={} hardware_ray_tracing={} "
                    "memory_budget={} usage_bytes={} budget_bytes={}",
                    caps.backend, shader_format_name(caps.shader_format), frames_in_flight(),
                    caps.max_push_constant_size, caps.uniform_buffer_offset_alignment,
                    caps.storage_buffer_offset_alignment, caps.max_bindless_textures,
                    caps.max_bindless_storage_buffers, caps.multi_draw_indirect,
                    caps.indirect_count, caps.timestamps, caps.async_compute, caps.unified_memory,
                    caps.hardware_ray_tracing, caps.memory_budget, budget.usage_bytes,
                    budget.budget_bytes);

    // 6. The bindless table and the bind groups.
    bindless_ = std::make_unique<VulkanBindlessTable>(device_info_.device, resources_->sampler(),
                                                      capabilities().max_bindless_textures);
    bind_groups_ = std::make_unique<VulkanBindGroups>(device_info_.device);

    // 7. The pipelines, whose layouts are built from the shaders' reflection.
    pipelines_ = std::make_unique<VulkanPipelineManager>(device_info_.device, bindless_->layout());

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
    destroy_readback();

    pipelines_.reset();
    bind_groups_.reset();
    bindless_.reset();
    uploads_.reset();
    resources_.reset();
    timings_.reset();
    frame_commands_.reset();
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
        // The pending uploads run too: the destructions below must not leave a recorded batch
        // naming a destroyed resource. When they cannot be submitted they stay pending, so the
        // destructions stay queued as well; the destructor releases every resource either way.
        bool flushed = true;
        try {
            uploads_->flush();
        } catch (const std::exception& error) {
            AURORE_LOG_ERROR("RHI", "wait_idle: the pending uploads were not submitted: {}",
                             error.what());
            flushed = false;
        }
        vkDeviceWaitIdle(device_info_.device);
        if (!flushed) {
            return;
        }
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
        // A deferred recreation (zero-extent surface) keeps the retry request alive.
        swapchain_needs_recreation_ = !swapchain_->recreate(width, height);
    }
}

BufferHandle VulkanDevice::create_buffer(const BufferDesc& desc) {
    return resources_->create_buffer(desc, uploads_->submission_count());
}

void VulkanDevice::defer_destruction(std::function<void()> destroy_fn) {
    deletion_queue_->schedule(std::move(destroy_fn), uploads_->pending_value());
}

void VulkanDevice::destroy_buffer(BufferHandle buffer) {
    // Rerouted through the deferred-deletion queue (spec 0004, resolves
    // TD-0002): the buffer may still be referenced by an in-flight
    // command buffer, so it must not be destroyed immediately. Retiring it first makes every later
    // compute bind refuse the handle (find_buffer skips it, 0035:T001).
    resources_->retire_buffer(buffer);
    defer_destruction(
        [resources = resources_.get(), buffer]() { resources->destroy_buffer(buffer); });
}

ImageHandle VulkanDevice::create_image(const ImageDesc& desc) {
    return resources_->create_image(desc);
}

MemoryRequirements VulkanDevice::memory_requirements(const ImageDesc& desc) const {
    return resources_->memory_requirements(desc);
}

MemoryRequirements VulkanDevice::memory_requirements(const BufferDesc& desc) const {
    return resources_->memory_requirements(desc);
}

MemoryHandle VulkanDevice::create_memory(const MemoryRequirements& requirements) {
    return resources_->create_memory(requirements);
}

void VulkanDevice::destroy_memory(MemoryHandle memory) {
    // After the destructions of what was placed in it: the queue keeps their order.
    defer_destruction(
        [resources = resources_.get(), memory]() { resources->destroy_memory(memory); });
}

ImageHandle VulkanDevice::create_placed_image(const ImageDesc& desc, MemoryHandle memory,
                                              std::uint64_t offset) {
    return resources_->create_image(desc, {.memory = memory, .offset = offset});
}

BufferHandle VulkanDevice::create_placed_buffer(const BufferDesc& desc, MemoryHandle memory,
                                                std::uint64_t offset) {
    return resources_->create_placed_buffer(desc, {.memory = memory, .offset = offset},
                                            uploads_->submission_count());
}

ImageHandle VulkanDevice::create_sampled_image(const SampledImageDesc& desc,
                                               std::span<const std::byte> data) {
    if (const char* error = sampled_image_desc_error(desc, data.size()); error != nullptr) {
        AURORE_LOG_ERROR("RHI", "create_sampled_image: {}.", error);
        return ImageHandle{};
    }
    const ImageHandle image =
        resources_->create_sampled_image(desc, data.data(), data.size(), *uploads_);
    if (image.valid()) {
        AURORE_LOG_INFO("RHI",
                        "Created sampled image ({}x{}x{}, {} layer(s){}, {} mip level(s), {} B "
                        "of initial data).",
                        desc.width, desc.height, desc.depth, desc.array_layers,
                        desc.cube ? ", cube" : "", desc.mip_levels, data.size());
    }
    return image;
}

bool VulkanDevice::run_compute_job(const std::function<void(CommandList&)>& record) {
    if (recording_frame_ || in_compute_job_) {
        AURORE_LOG_ERROR("RHI",
                         "run_compute_job: not allowed while a frame or another job is recording.");
        return false;
    }
    if (!record) {
        AURORE_LOG_ERROR("RHI", "run_compute_job: the record callback is empty.");
        return false;
    }
    struct JobScope {
        bool& flag;
        explicit JobScope(bool& value) : flag(value) {
            flag = true;
        }
        JobScope(const JobScope&) = delete;
        JobScope& operator=(const JobScope&) = delete;
        ~JobScope() {
            flag = false;
        }
    } job_scope(in_compute_job_);
    // Only a job that threw, so was never submitted, leaves something here.
    bind_groups_->recycle(VulkanBindGroups::kJobArena);
    uploads_->submit_and_wait([&](VkCommandBuffer cmd) {
        VulkanCommandList commands(cmd, VK_NULL_HANDLE, VK_NULL_HANDLE,
                                   VkExtent2D{.width = 0, .height = 0}, *resources_, *pipelines_,
                                   {.groups = *bind_groups_,
                                    .arena = VulkanBindGroups::kJobArena,
                                    .bindless = bindless_->set()});
        record(commands);

        // What the job wrote is released to every later reader (a frame's shaders, a later job, a
        // copy, a host map): submission order on the one queue carries the barrier to the later
        // submissions, and the wait for the job covers the host. Images also need the layout
        // transitions `record` made.
        VkMemoryBarrier2 release{};
        release.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        release.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        release.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
        release.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_2_HOST_BIT;
        release.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT |
                                VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_HOST_READ_BIT;
        cmd_pipeline_barrier2(cmd, {}, {}, {&release, 1});
    });
    bind_groups_->recycle(VulkanBindGroups::kJobArena);
    return true;
}

void VulkanDevice::destroy_image(ImageHandle image) {
    // Rerouted through the deferred-deletion queue for the same reason
    // as destroy_buffer(). Not explicitly named in spec 0004's R1
    // (which calls out Texture/BufferHandle/PipelineHandle), but the
    // same in-flight-usage hazard applies identically to a plain
    // ImageHandle (e.g. a sample's depth buffer,
    // recreated via destroy_image()+create_image() on window resize
    // while frames may still be in flight) — see report for rationale.
    resources_->retire_image(image);
    defer_destruction([resources = resources_.get(), image]() { resources->destroy_image(image); });
}

void VulkanDevice::ensure_readback(std::size_t bytes) {
    if (readback_capacity_ >= bytes) {
        return;
    }

    // Both readbacks wait for their copy. No earlier copy can still
    // be using the staging allocation when a larger request arrives.
    destroy_readback();
    try {
        VkBufferCreateInfo buffer_info{};
        buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        buffer_info.size = bytes;
        buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo allocation_info{};
        allocation_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        allocation_info.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        allocation_info.flags =
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VK_CHECK(vmaCreateBuffer(resources_->allocator(), &buffer_info, &allocation_info,
                                 &readback_buffer_, &readback_allocation_,
                                 &readback_allocation_info_));

        readback_capacity_ = bytes;

        VkMemoryPropertyFlags memory_properties = 0;
        vmaGetAllocationMemoryProperties(resources_->allocator(), readback_allocation_,
                                         &memory_properties);
        AURORE_LOG_INFO("RHI",
                        "Pixel readback staging: payload_bytes={}, allocation_bytes={}, "
                        "memory_type={}, memory_flags={}, host_coherent={}.",
                        buffer_info.size, readback_allocation_info_.size,
                        readback_allocation_info_.memoryType, memory_properties,
                        (memory_properties & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) != 0);
    } catch (...) {
        destroy_readback();
        throw;
    }
}

void VulkanDevice::destroy_readback() noexcept {
    readback_capacity_ = 0;
    if (readback_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(resources_->allocator(), readback_buffer_, readback_allocation_);
        readback_buffer_ = VK_NULL_HANDLE;
        readback_allocation_ = VK_NULL_HANDLE;
        readback_allocation_info_ = {};
    }
}

std::optional<std::array<std::uint32_t, 2>>
VulkanDevice::read_image_pixel_uint2_sync(ImageHandle image, std::uint32_t x, std::uint32_t y) {
    if (recording_frame_) {
        return std::nullopt;
    }
    const VulkanImageRecord* record = resources_->find_image(image);
    if (record == nullptr || record->format != Format::R32G32_UINT || record->array_layers != 1 ||
        !has_flag(record->usage, ImageUsage::ColorAttachment) ||
        !has_flag(record->usage, ImageUsage::TransferSrc) || x >= record->width ||
        y >= record->height) {
        return std::nullopt;
    }

    std::array<std::uint32_t, 2> words{};
    readback_sync(record->image, ResourceState::ColorAttachmentWrite, x, y, 1, 1,
                  std::as_writable_bytes(std::span{words}));
    return words;
}

std::optional<std::vector<std::uint8_t>>
VulkanDevice::read_image_rgba8_sync(ImageHandle image, std::uint32_t x, std::uint32_t y,
                                    std::uint32_t width, std::uint32_t height) {
    if (recording_frame_ || in_compute_job_) {
        return std::nullopt;
    }
    const VulkanImageRecord* record = resources_->find_image(image);
    if (record == nullptr || record->mip_levels != 1 || record->depth != 1) {
        return std::nullopt;
    }
    const ImageDesc desc{.width = record->width,
                         .height = record->height,
                         .format = record->format,
                         .usage = record->usage,
                         .array_layers = record->array_layers};
    const auto bytes = rgba8_readback_bytes(desc, x, y, width, height);
    if (bytes == 0) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> pixels(bytes);
    readback_sync(record->image, ResourceState::ShaderReadOnly, x, y, width, height,
                  std::as_writable_bytes(std::span{pixels}));
    return pixels;
}

void VulkanDevice::readback_sync(VkImage image, ResourceState resting, std::uint32_t x,
                                 std::uint32_t y, std::uint32_t width, std::uint32_t height,
                                 std::span<std::byte> destination) {
    ensure_readback(destination.size());
    uploads_->submit_and_wait([&](VkCommandBuffer cmd) {
        // Each readback contract specifies its resting state. Restore it after the copy.
        const VkImageMemoryBarrier2 to_transfer =
            make_image_barrier(image, resting, ResourceState::TransferSrc);
        cmd_pipeline_barrier2(cmd, {&to_transfer, 1});

        VkBufferImageCopy copy{};
        copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        copy.imageSubresource.mipLevel = 0;
        copy.imageSubresource.baseArrayLayer = 0;
        copy.imageSubresource.layerCount = 1;
        copy.imageOffset = {static_cast<std::int32_t>(x), static_cast<std::int32_t>(y), 0};
        copy.imageExtent = {width, height, 1};
        vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback_buffer_,
                               1, &copy);

        const VkImageMemoryBarrier2 restore =
            make_image_barrier(image, ResourceState::TransferSrc, resting);
        VkBufferMemoryBarrier2 to_host{};
        to_host.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
        to_host.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        to_host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        to_host.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_host.buffer = readback_buffer_;
        to_host.size = destination.size();
        cmd_pipeline_barrier2(cmd, {&restore, 1}, {&to_host, 1});
    });

    // VMA aligns this allocation-relative range to nonCoherentAtomSize and
    // skips invalidation on coherent memory. GPU completion alone is not enough.
    VK_CHECK(vmaInvalidateAllocation(resources_->allocator(), readback_allocation_, 0,
                                     destination.size()));
    std::memcpy(destination.data(), readback_allocation_info_.pMappedData, destination.size());
}

PipelineHandle VulkanDevice::create_graphics_pipeline(const GraphicsPipelineDesc& desc) {
    if (desc.auxiliary_color_attachment_format != Format::Undefined) {
        if (device_info_.properties.limits.maxColorAttachments < 2) {
            AURORE_LOG_ERROR("RHI",
                             "Auxiliary color output requires maxColorAttachments >= 2; "
                             "device reports {}.",
                             device_info_.properties.limits.maxColorAttachments);
            throw std::runtime_error("Device does not support two color outputs");
        }
        resources_->require_uint2_attachment_support();
    }
    require_push_constant_size(desc.push_constant_size);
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
    require_push_constant_size(desc.push_constant_size);
    return pipelines_->create_compute_pipeline(desc);
}

void VulkanDevice::require_push_constant_size(std::uint32_t size) const {
    const std::uint32_t limit = device_info_.properties.limits.maxPushConstantsSize;
    if (const char* error = push_constant_size_error(size, limit); error != nullptr) {
        AURORE_LOG_ERROR("RHI", "Pipeline refused: {} ({} bytes, device limit {}).", error, size,
                         limit);
        throw std::invalid_argument(error);
    }
}

void VulkanDevice::destroy_pipeline(PipelineHandle pipeline) {
    // Rerouted through the deferred-deletion queue for the same reason
    // as destroy_buffer().
    deletion_queue_->schedule(
        [pipelines = pipelines_.get(), pipeline]() { pipelines->destroy_pipeline(pipeline); });
}

void VulkanDevice::upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                                      std::size_t size) {
    resources_->upload_buffer_data(buffer, offset, data, size, *uploads_);
}

Texture VulkanDevice::make_texture(const TextureDesc& desc, const void* pixels, std::size_t size) {
    if (bindless_->members().free_count() == 0) {
        AURORE_LOG_ERROR("RHI", "create_texture: all {} bindless texture slots are in use.",
                         bindless_->members().capacity());
        return Texture{};
    }
    const ImageHandle image = pixels == nullptr
                                  ? resources_->begin_texture_image(desc)
                                  : resources_->create_texture_image(desc, pixels, size, *uploads_);
    if (!image.valid()) {
        return Texture{};
    }
    try {
        return Texture{.image = image,
                       .bindless_index = bindless_->add(image, resources_->get_image_view(image))};
    } catch (...) {
        destroy_image(image); // its upload is already recorded
        throw;
    }
}

Texture VulkanDevice::create_texture(const TextureDesc& desc, std::span<const std::byte> pixels) {
    if (const char* error = texture_desc_error(desc, pixels.size()); error != nullptr) {
        AURORE_LOG_ERROR("RHI", "create_texture: {}.", error);
        return Texture{};
    }
    const Texture texture = make_texture(desc, pixels.data(), pixels.size());
    if (texture.valid()) {
        AURORE_LOG_INFO("RHI", "Created texture ({}x{}, {} mip level(s), {}) in bindless slot {}.",
                        desc.width, desc.height, texture_mip_levels(desc),
                        desc.format == Format::R8G8B8A8_SRGB ? "sRGB" : "UNORM",
                        texture.bindless_index);
    }
    return texture;
}

Texture VulkanDevice::begin_texture(const TextureDesc& desc) {
    const std::size_t bytes = std::size_t{desc.width} * desc.height * 4;
    if (const char* error = texture_desc_error(desc, bytes); error != nullptr) {
        AURORE_LOG_ERROR("RHI", "begin_texture: {}.", error);
        return Texture{};
    }
    return make_texture(desc, nullptr, 0);
}

void VulkanDevice::upload_texture_rows(Texture texture, std::uint32_t first_row,
                                       std::span<const std::byte> pixels) {
    resources_->upload_texture_rows(texture.image, first_row, pixels.data(), pixels.size(),
                                    *uploads_);
}

Texture VulkanDevice::create_texture_from_file(const std::filesystem::path& path) {
    int width = 0;
    int height = 0;
    int source_channels = 0;
    stbi_uc* pixels =
        stbi_load(core::to_utf8(path).c_str(), &width, &height, &source_channels, STBI_rgb_alpha);
    if (pixels == nullptr) {
        AURORE_LOG_FATAL("RHI", "Failed to load texture '{}': {}", core::to_utf8(path),
                         stbi_failure_reason());
        return Texture{};
    }

    // The historical file path: sRGB colour, one mip level, no extent cap beyond the device's.
    const TextureDesc desc{.width = static_cast<std::uint32_t>(width),
                           .height = static_cast<std::uint32_t>(height),
                           .format = Format::R8G8B8A8_SRGB,
                           .generate_mips = false};
    const std::size_t size = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    Texture texture{};
    try {
        texture = make_texture(desc, pixels, size);
    } catch (...) {
        stbi_image_free(pixels);
        throw;
    }
    stbi_image_free(pixels);

    if (texture.valid()) {
        AURORE_LOG_INFO("RHI", "Loaded texture '{}' ({}x{}) into bindless slot {}.",
                        core::to_utf8(path), width, height, texture.bindless_index);
    }
    return texture;
}

void VulkanDevice::destroy_texture(Texture texture) {
    // Rerouted through the deferred-deletion queue (spec 0004 R1/R3):
    // both the bindless slot free and the image destruction must
    // happen together, in the SAME deferred callback, so that the
    // slot cannot be reallocated to a new texture while the GPU might
    // still be reading the old image through that slot index.
    resources_->retire_image(texture.image);
    defer_destruction([bindless = bindless_.get(), resources = resources_.get(), texture]() {
        if (texture.bindless_index != kInvalidBindlessIndex) {
            bindless->remove(texture.bindless_index);
        }
        resources->destroy_image(texture.image);
    });
}

// A destroyed texture's slot is freed by destroy_texture's deferred callback, so it counts as in
// use here, exactly as allocation sees it.
std::uint32_t VulkanDevice::free_texture_slots() const noexcept {
    return bindless_->members().free_count();
}

std::span<const GpuPassTiming> VulkanDevice::gpu_timings() {
    return timings_->poll();
}

bool VulkanDevice::render_frame(const std::function<void(CommandList&)>& record_commands) {
    if (in_compute_job_) {
        AURORE_LOG_ERROR("RHI", "render_frame: not allowed while a compute job is recording.");
        return false;
    }
    if (device_lost_) {
        throw DeviceLostError("render_frame: the device was lost in an earlier frame");
    }
    if (!swapchain_ || current_width_ <= 0 || current_height_ <= 0) {
        return false;
    }

    if (swapchain_needs_recreation_) {
        resize_swapchain(current_width_, current_height_);
        if (swapchain_needs_recreation_) {
            return false; // surface has no real extent yet (minimized): retry next frame
        }
    }

    frame_context_->wait_for_in_flight_fence();
    vmaSetCurrentFrameIndex(resources_->allocator(), budget_frame_++);
    // Retire this slot's timestamps before its fence or pool can be reset.
    timings_->retire(frame_context_->current_frame_index());

    // This slot's previous bind groups are no longer in use.
    bind_groups_->recycle(frame_context_->current_frame_index());

    // Safe point: this frame slot's in-flight fence has just been
    // waited on, so any resource scheduled for deletion far enough in
    // the past is now guaranteed to no longer be referenced by any
    // in-flight command buffer.
    deletion_queue_->advance_frame_and_flush(uploads_->completed_value());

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

    // Only now is this frame certain to be submitted, so the slot's fence may be reset.
    frame_context_->reset_in_flight_fence();

    // From here to the submission the fence is unsignalled and the acquire semaphore pending: a
    // failure still submits and presents a minimal frame, or the next wait on this slot would never
    // return (ADR-0043 Decision 7). Every unwound scope (labels, a rendering pass) has finished
    // with the command buffer when the handler resets it.
    try {
        record_frame(image_index, record_commands);
        submit_frame(frame, image_index);
    } catch (const DeviceLostError&) {
        device_lost_ = true;
        throw;
    } catch (...) {
        recover_frame(frame, image_index);
        throw;
    }

    VK_CHECK(present_frame(image_index));
    frame_context_->advance_frame();
    return true;
}

void VulkanDevice::record_frame(std::uint32_t image_index,
                                const std::function<void(CommandList&)>& record_commands) {
    const std::uint32_t slot = frame_context_->current_frame_index();
    frame_commands_->begin_frame(slot);
    timings_->begin_frame(slot);

    const VulkanCommandList::Sets sets{
        .groups = *bind_groups_, .arena = slot, .bindless = bindless_->set()};
    VulkanCommandList async_list(QueueType::AsyncCompute,
                                 {.commands = *frame_commands_, .timings = *timings_}, *resources_,
                                 *pipelines_, sets);
    VulkanCommandList cmd_list(QueueType::Graphics,
                               {.commands = *frame_commands_,
                                .timings = *timings_,
                                .swapchain_image = swapchain_->image(image_index),
                                .swapchain_image_view = swapchain_->image_view(image_index),
                                .extent = swapchain_->extent(),
                                .async = capabilities().async_compute ? &async_list : nullptr},
                               *resources_, *pipelines_, sets);

    // Around both queues' work: the passes of the two may overlap, so only this shows what an async
    // one saves.
    timings_->begin_label(frame_commands_->commands(QueueType::Graphics), "GPU frame");

    // Transition swapchain image: Undefined -> ColorAttachmentWrite
    cmd_list.transition_swapchain_image({
        .before = ResourceState::Undefined,
        .after = ResourceState::ColorAttachmentWrite,
    });

    if (record_commands) {
        struct RecordingScope {
            bool& recording;
            explicit RecordingScope(bool& flag) : recording(flag) {
                recording = true;
            }
            ~RecordingScope() {
                recording = false;
            }
        } recording_scope(recording_frame_);
        record_commands(cmd_list);
    }

    // The frame's fence, signalled by the last graphics submission, covers the compute work too.
    cmd_list.wait(async_list.signal());
    timings_->end_label(frame_commands_->commands(QueueType::Graphics));

    // Transition swapchain image: ColorAttachmentWrite -> PresentSrc
    cmd_list.transition_swapchain_image({
        .before = ResourceState::ColorAttachmentWrite,
        .after = ResourceState::PresentSrc,
    });
}

void VulkanDevice::submit_frame(const FrameData& frame, std::uint32_t image_index) {
    // Resources uploaded since the last submission, also while this frame was recorded.
    uploads_->flush();
    frame_commands_->submit({.image_available = frame.image_available_semaphore,
                             .render_finished = swapchain_->render_finished_semaphore(image_index),
                             .fence = frame.in_flight_fence,
                             .uploads = uploads_->timeline(),
                             .upload_value = uploads_->submitted_value()});
    uploads_->note_frame_submission();
    timings_->submitted(frame.in_flight_fence);
}

VkResult VulkanDevice::present_frame(std::uint32_t image_index) {
    const VkResult result = swapchain_->present(device_info_.graphics_queue, image_index,
                                                swapchain_->render_finished_semaphore(image_index));
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        swapchain_needs_recreation_ = true;
        return VK_SUCCESS;
    }
    return result;
}

void VulkanDevice::recover_frame(const FrameData& frame, std::uint32_t image_index) {
    AURORE_LOG_ERROR("RHI", "render_frame: recording failed; an empty frame is presented.");
    try {
        record_frame(image_index, {});
        submit_frame(frame, image_index);
    } catch (const std::exception& error) {
        // Nothing will signal this slot's fence any more: refuse later frames instead of hanging.
        device_lost_ = true;
        AURORE_LOG_FATAL("RHI", "render_frame: the empty frame failed too: {}", error.what());
        return;
    }
    // The caller's exception is the one to report; a lost device also fails the next frame's wait.
    if (const VkResult result = present_frame(image_index); result != VK_SUCCESS) {
        AURORE_LOG_ERROR("RHI", "render_frame: the empty frame was not presented (VkResult={}).",
                         static_cast<int>(result));
    }
    frame_context_->advance_frame();
}

} // namespace aurore::rhi
