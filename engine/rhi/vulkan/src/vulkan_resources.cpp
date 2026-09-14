#include "vulkan_resources.hpp"

#include <cstring>
#include <stdexcept>

#include "vulkan_barriers.hpp"

namespace aurore::rhi {

namespace {

VkFormat to_vk_format(Format format) noexcept {
    switch (format) {
    case Format::Undefined:
        return VK_FORMAT_UNDEFINED;
    case Format::R8G8B8A8_UNORM:
        return VK_FORMAT_R8G8B8A8_UNORM;
    case Format::R8G8B8A8_SRGB:
        return VK_FORMAT_R8G8B8A8_SRGB;
    case Format::B8G8R8A8_UNORM:
        return VK_FORMAT_B8G8R8A8_UNORM;
    case Format::B8G8R8A8_SRGB:
        return VK_FORMAT_B8G8R8A8_SRGB;
    case Format::R32G32_SFLOAT:
        return VK_FORMAT_R32G32_SFLOAT;
    case Format::R32G32B32_SFLOAT:
        return VK_FORMAT_R32G32B32_SFLOAT;
    case Format::R32G32B32A32_SFLOAT:
        return VK_FORMAT_R32G32B32A32_SFLOAT;
    case Format::D32_SFLOAT:
        return VK_FORMAT_D32_SFLOAT;
    }
    return VK_FORMAT_UNDEFINED;
}

VkBufferUsageFlags to_vk_buffer_usage(BufferUsage usage) noexcept {
    VkBufferUsageFlags flags = 0;
    if (has_flag(usage, BufferUsage::VertexBuffer)) {
        flags |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    }
    if (has_flag(usage, BufferUsage::IndexBuffer)) {
        flags |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    }
    if (has_flag(usage, BufferUsage::UniformBuffer)) {
        flags |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    }
    if (has_flag(usage, BufferUsage::StorageBuffer)) {
        flags |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    }
    if (has_flag(usage, BufferUsage::TransferSrc)) {
        flags |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    }
    if (has_flag(usage, BufferUsage::TransferDst)) {
        flags |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    }
    return flags;
}

VkImageUsageFlags to_vk_image_usage(ImageUsage usage) noexcept {
    VkImageUsageFlags flags = 0;
    if (has_flag(usage, ImageUsage::ColorAttachment)) {
        flags |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    }
    if (has_flag(usage, ImageUsage::DepthStencilAttachment)) {
        flags |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    }
    if (has_flag(usage, ImageUsage::Sampled)) {
        flags |= VK_IMAGE_USAGE_SAMPLED_BIT;
    }
    if (has_flag(usage, ImageUsage::Storage)) {
        flags |= VK_IMAGE_USAGE_STORAGE_BIT;
    }
    if (has_flag(usage, ImageUsage::TransferSrc)) {
        flags |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    }
    if (has_flag(usage, ImageUsage::TransferDst)) {
        flags |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    }
    return flags;
}

} // namespace

VulkanResourceManager::VulkanResourceManager(VkInstance instance, VkPhysicalDevice physical_device,
                                             VkDevice device)
    : device_(device) {
    VmaVulkanFunctions vulkan_functions{};
    vulkan_functions.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    vulkan_functions.vkGetDeviceProcAddr = vkGetDeviceProcAddr;

    VmaAllocatorCreateInfo allocator_info{};
    allocator_info.vulkanApiVersion = VK_API_VERSION_1_3;
    allocator_info.physicalDevice = physical_device;
    allocator_info.device = device;
    allocator_info.instance = instance;
    allocator_info.pVulkanFunctions = &vulkan_functions;
    allocator_info.flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;

    VK_CHECK(vmaCreateAllocator(&allocator_info, &allocator_));
    AURORE_LOG_INFO("RHI", "VMA allocator initialized.");

    // T004: one shared sampler for all bindless textures (linear, repeat).
    VkSamplerCreateInfo sampler_info{};
    sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_info.magFilter = VK_FILTER_LINEAR;
    sampler_info.minFilter = VK_FILTER_LINEAR;
    sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler_info.anisotropyEnable = VK_FALSE;
    sampler_info.maxAnisotropy = 1.0F;
    sampler_info.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    sampler_info.unnormalizedCoordinates = VK_FALSE;
    sampler_info.compareEnable = VK_FALSE;
    sampler_info.compareOp = VK_COMPARE_OP_ALWAYS;
    sampler_info.minLod = 0.0F;
    sampler_info.maxLod = 0.0F;

    VK_CHECK(vkCreateSampler(device_, &sampler_info, nullptr, &sampler_));
}

VulkanResourceManager::~VulkanResourceManager() {
    if (sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device_, sampler_, nullptr);
        sampler_ = VK_NULL_HANDLE;
    }

    for (auto& [id, record] : images_) {
        for (VkImageView layer_view : record.layer_views) {
            if (layer_view != VK_NULL_HANDLE) {
                vkDestroyImageView(device_, layer_view, nullptr);
            }
        }
        if (record.view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, record.view, nullptr);
        }
        if (record.image != VK_NULL_HANDLE) {
            vmaDestroyImage(allocator_, record.image, record.allocation);
        }
    }
    images_.clear();

    for (auto& [id, record] : buffers_) {
        if (record.buffer != VK_NULL_HANDLE) {
            vmaDestroyBuffer(allocator_, record.buffer, record.allocation);
        }
    }
    buffers_.clear();

    if (allocator_ != VK_NULL_HANDLE) {
        vmaDestroyAllocator(allocator_);
        allocator_ = VK_NULL_HANDLE;
    }
}

VulkanResourceManager::VulkanResourceManager(VulkanResourceManager&& other) noexcept
    : device_(other.device_), allocator_(other.allocator_), sampler_(other.sampler_),
      next_buffer_id_(other.next_buffer_id_), next_image_id_(other.next_image_id_),
      buffers_(std::move(other.buffers_)), images_(std::move(other.images_)) {
    other.allocator_ = VK_NULL_HANDLE;
    other.sampler_ = VK_NULL_HANDLE;
}

VulkanResourceManager& VulkanResourceManager::operator=(VulkanResourceManager&& other) noexcept {
    if (this != &other) {
        this->~VulkanResourceManager();
        device_ = other.device_;
        allocator_ = other.allocator_;
        sampler_ = other.sampler_;
        next_buffer_id_ = other.next_buffer_id_;
        next_image_id_ = other.next_image_id_;
        buffers_ = std::move(other.buffers_);
        images_ = std::move(other.images_);
        other.allocator_ = VK_NULL_HANDLE;
        other.sampler_ = VK_NULL_HANDLE;
    }
    return *this;
}

BufferHandle VulkanResourceManager::create_buffer(const BufferDesc& desc) {
    VkBufferCreateInfo buffer_info{};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = desc.size;
    buffer_info.usage = to_vk_buffer_usage(desc.usage);
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo alloc_create_info{};
    switch (desc.memory) {
    case MemoryUsage::GpuOnly:
        alloc_create_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        break;
    case MemoryUsage::CpuToGpu:
        alloc_create_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        alloc_create_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                  VMA_ALLOCATION_CREATE_MAPPED_BIT;
        break;
    case MemoryUsage::GpuToCpu:
        alloc_create_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        alloc_create_info.flags =
            VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        break;
    }

    VulkanBufferRecord record{};
    record.size = desc.size;
    record.usage = desc.usage;
    record.memory = desc.memory;

    VK_CHECK(vmaCreateBuffer(allocator_, &buffer_info, &alloc_create_info, &record.buffer,
                             &record.allocation, &record.allocation_info));

    const uint64_t id = next_buffer_id_++;
    buffers_.emplace(id, record);

    return BufferHandle{.id = id};
}

void VulkanResourceManager::destroy_buffer(BufferHandle handle) {
    auto it = buffers_.find(handle.id);
    if (it != buffers_.end()) {
        vmaDestroyBuffer(allocator_, it->second.buffer, it->second.allocation);
        buffers_.erase(it);
    }
}

ImageHandle VulkanResourceManager::create_image(const ImageDesc& desc) {
    const std::uint32_t array_layers = desc.array_layers > 0 ? desc.array_layers : 1;
    const bool is_array = array_layers > 1;

    VkImageCreateInfo image_info{};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.extent.width = desc.width;
    image_info.extent.height = desc.height;
    image_info.extent.depth = 1;
    image_info.mipLevels = 1;
    image_info.arrayLayers = array_layers;
    image_info.format = to_vk_format(desc.format);
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    image_info.usage = to_vk_image_usage(desc.usage);
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo alloc_create_info{};
    alloc_create_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

    VulkanImageRecord record{};
    record.width = desc.width;
    record.height = desc.height;
    record.format = desc.format;
    record.array_layers = array_layers;

    VmaAllocationInfo alloc_info{};
    VK_CHECK(vmaCreateImage(allocator_, &image_info, &alloc_create_info, &record.image,
                            &record.allocation, &alloc_info));

    // Depth/stencil formats need VK_IMAGE_ASPECT_DEPTH_BIT (and, for
    // formats with a stencil component, VK_IMAGE_ASPECT_STENCIL_BIT too —
    // not needed yet, M3 only uses D32_SFLOAT which has no stencil).
    const VkImageAspectFlags aspect_mask =
        (desc.format == Format::D32_SFLOAT) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;

    // "Whole array" (or, for the array_layers == 1 case, plain 2D) view —
    // used for sampling (e.g. the color pass reading all shadow
    // cascades). Unchanged behavior for array_layers == 1.
    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = record.image;
    view_info.viewType = is_array ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = image_info.format;
    view_info.subresourceRange.aspectMask = aspect_mask;
    view_info.subresourceRange.baseMipLevel = 0;
    view_info.subresourceRange.levelCount = 1;
    view_info.subresourceRange.baseArrayLayer = 0;
    view_info.subresourceRange.layerCount = array_layers;

    VK_CHECK(vkCreateImageView(device_, &view_info, nullptr, &record.view));

    // Spec 0009 T006: one additional single-layer view per layer, for
    // rendering into one layer at a time (e.g. the shadow pass writing
    // cascade i via begin_shadow_rendering). Only created when
    // array_layers > 1 — single-layer images are unaffected.
    if (is_array) {
        record.layer_views.reserve(array_layers);
        for (std::uint32_t layer = 0; layer < array_layers; ++layer) {
            VkImageViewCreateInfo layer_view_info{};
            layer_view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            layer_view_info.image = record.image;
            layer_view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
            layer_view_info.format = image_info.format;
            layer_view_info.subresourceRange.aspectMask = aspect_mask;
            layer_view_info.subresourceRange.baseMipLevel = 0;
            layer_view_info.subresourceRange.levelCount = 1;
            layer_view_info.subresourceRange.baseArrayLayer = layer;
            layer_view_info.subresourceRange.layerCount = 1;

            VkImageView layer_view = VK_NULL_HANDLE;
            VK_CHECK(vkCreateImageView(device_, &layer_view_info, nullptr, &layer_view));
            record.layer_views.push_back(layer_view);
        }
    }

    const uint64_t id = next_image_id_++;
    images_.emplace(id, record);

    return ImageHandle{.id = id};
}

void VulkanResourceManager::destroy_image(ImageHandle handle) {
    auto it = images_.find(handle.id);
    if (it != images_.end()) {
        for (VkImageView layer_view : it->second.layer_views) {
            if (layer_view != VK_NULL_HANDLE) {
                vkDestroyImageView(device_, layer_view, nullptr);
            }
        }
        if (it->second.view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, it->second.view, nullptr);
        }
        vmaDestroyImage(allocator_, it->second.image, it->second.allocation);
        images_.erase(it);
    }
}

ImageHandle VulkanResourceManager::create_texture_image(std::uint32_t width, std::uint32_t height,
                                                        const void* pixels, std::size_t size,
                                                        VkQueue queue,
                                                        uint32_t queue_family_index) {
    // 1. Create the GPU-resident sampled image (R8G8B8A8_SRGB, T004).
    VkImageCreateInfo image_info{};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.extent.width = width;
    image_info.extent.height = height;
    image_info.extent.depth = 1;
    image_info.mipLevels = 1;
    image_info.arrayLayers = 1;
    image_info.format = VK_FORMAT_R8G8B8A8_SRGB;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    image_info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo alloc_create_info{};
    alloc_create_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

    VulkanImageRecord record{};
    record.width = width;
    record.height = height;
    record.format = Format::R8G8B8A8_SRGB;

    VmaAllocationInfo alloc_info{};
    VK_CHECK(vmaCreateImage(allocator_, &image_info, &alloc_create_info, &record.image,
                            &record.allocation, &alloc_info));

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = record.image;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = image_info.format;
    view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view_info.subresourceRange.baseMipLevel = 0;
    view_info.subresourceRange.levelCount = 1;
    view_info.subresourceRange.baseArrayLayer = 0;
    view_info.subresourceRange.layerCount = 1;

    VK_CHECK(vkCreateImageView(device_, &view_info, nullptr, &record.view));

    // 2. Staging buffer holding the decoded pixel data.
    VkBufferCreateInfo staging_buffer_info{};
    staging_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    staging_buffer_info.size = size;
    staging_buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    staging_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo staging_alloc_info{};
    staging_alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    staging_alloc_info.flags =
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

    VkBuffer staging_buffer = VK_NULL_HANDLE;
    VmaAllocation staging_allocation = VK_NULL_HANDLE;
    VmaAllocationInfo staging_alloc_result{};

    VK_CHECK(vmaCreateBuffer(allocator_, &staging_buffer_info, &staging_alloc_info, &staging_buffer,
                             &staging_allocation, &staging_alloc_result));

    std::memcpy(staging_alloc_result.pMappedData, pixels, size);

    // 3. One-time command buffer: transition to TransferDst, copy, then
    // transition to ShaderReadOnly — same synchronous fence-wait pattern
    // as upload_buffer_data.
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = queue_family_index;

    VkCommandPool pool = VK_NULL_HANDLE;
    VK_CHECK(vkCreateCommandPool(device_, &pool_info, nullptr, &pool));

    VkCommandBufferAllocateInfo cmd_alloc_info{};
    cmd_alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmd_alloc_info.commandPool = pool;
    cmd_alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmd_alloc_info.commandBufferCount = 1;

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateCommandBuffers(device_, &cmd_alloc_info, &cmd));

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(cmd, &begin_info));

    const VkImageMemoryBarrier2 to_transfer_dst =
        make_image_barrier(record.image, ResourceState::Undefined, ResourceState::TransferDst);
    cmd_pipeline_barrier2(cmd, {&to_transfer_dst, 1});

    VkBufferImageCopy copy_region{};
    copy_region.bufferOffset = 0;
    copy_region.bufferRowLength = 0;
    copy_region.bufferImageHeight = 0;
    copy_region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy_region.imageSubresource.mipLevel = 0;
    copy_region.imageSubresource.baseArrayLayer = 0;
    copy_region.imageSubresource.layerCount = 1;
    copy_region.imageExtent = {width, height, 1};
    vkCmdCopyBufferToImage(cmd, staging_buffer, record.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           1, &copy_region);

    const VkImageMemoryBarrier2 to_shader_read =
        make_image_barrier(record.image, ResourceState::TransferDst, ResourceState::ShaderReadOnly);
    cmd_pipeline_barrier2(cmd, {&to_shader_read, 1});

    VK_CHECK(vkEndCommandBuffer(cmd));

    VkSubmitInfo submit_info{};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &cmd;

    VkFenceCreateInfo fence_info{};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    VK_CHECK(vkCreateFence(device_, &fence_info, nullptr, &fence));

    VK_CHECK(vkQueueSubmit(queue, 1, &submit_info, fence));
    VK_CHECK(vkWaitForFences(device_, 1, &fence, VK_TRUE, std::numeric_limits<uint64_t>::max()));

    vkDestroyFence(device_, fence, nullptr);
    vkDestroyCommandPool(device_, pool, nullptr);
    vmaDestroyBuffer(allocator_, staging_buffer, staging_allocation);

    const uint64_t id = next_image_id_++;
    images_.emplace(id, record);

    return ImageHandle{.id = id};
}

void VulkanResourceManager::upload_buffer_data(BufferHandle buffer, std::size_t offset,
                                               const void* data, std::size_t size, VkQueue queue,
                                               uint32_t queue_family_index) {
    auto it = buffers_.find(buffer.id);
    if (it == buffers_.end()) {
        AURORE_LOG_ERROR("RHI", "upload_buffer_data: Buffer handle {} not found.", buffer.id);
        return;
    }

    if (it->second.memory == MemoryUsage::CpuToGpu) {
        // Direct mapped copy
        void* mapped = nullptr;
        VK_CHECK(vmaMapMemory(allocator_, it->second.allocation, &mapped));
        std::memcpy(static_cast<char*>(mapped) + offset, data, size);
        vmaUnmapMemory(allocator_, it->second.allocation);
        return;
    }

    // Staging buffer approach
    VkBufferCreateInfo staging_buffer_info{};
    staging_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    staging_buffer_info.size = size;
    staging_buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    staging_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo staging_alloc_info{};
    staging_alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    staging_alloc_info.flags =
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

    VkBuffer staging_buffer = VK_NULL_HANDLE;
    VmaAllocation staging_allocation = VK_NULL_HANDLE;
    VmaAllocationInfo staging_alloc_result{};

    VK_CHECK(vmaCreateBuffer(allocator_, &staging_buffer_info, &staging_alloc_info, &staging_buffer,
                             &staging_allocation, &staging_alloc_result));

    std::memcpy(staging_alloc_result.pMappedData, data, size);

    // Command pool & buffer for single-time transfer
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = queue_family_index;

    VkCommandPool pool = VK_NULL_HANDLE;
    VK_CHECK(vkCreateCommandPool(device_, &pool_info, nullptr, &pool));

    VkCommandBufferAllocateInfo cmd_alloc_info{};
    cmd_alloc_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmd_alloc_info.commandPool = pool;
    cmd_alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmd_alloc_info.commandBufferCount = 1;

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateCommandBuffers(device_, &cmd_alloc_info, &cmd));

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VK_CHECK(vkBeginCommandBuffer(cmd, &begin_info));

    VkBufferCopy copy_region{};
    copy_region.srcOffset = 0;
    copy_region.dstOffset = offset;
    copy_region.size = size;
    vkCmdCopyBuffer(cmd, staging_buffer, it->second.buffer, 1, &copy_region);

    VK_CHECK(vkEndCommandBuffer(cmd));

    VkSubmitInfo submit_info{};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &cmd;

    VkFenceCreateInfo fence_info{};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    VK_CHECK(vkCreateFence(device_, &fence_info, nullptr, &fence));

    VK_CHECK(vkQueueSubmit(queue, 1, &submit_info, fence));
    VK_CHECK(vkWaitForFences(device_, 1, &fence, VK_TRUE, std::numeric_limits<uint64_t>::max()));

    vkDestroyFence(device_, fence, nullptr);
    vkDestroyCommandPool(device_, pool, nullptr);
    vmaDestroyBuffer(allocator_, staging_buffer, staging_allocation);
}

VkBuffer VulkanResourceManager::get_buffer(BufferHandle handle) const {
    auto it = buffers_.find(handle.id);
    return it != buffers_.end() ? it->second.buffer : VK_NULL_HANDLE;
}

VkImage VulkanResourceManager::get_image(ImageHandle handle) const {
    auto it = images_.find(handle.id);
    return it != images_.end() ? it->second.image : VK_NULL_HANDLE;
}

VkImageView VulkanResourceManager::get_image_view(ImageHandle handle) const {
    auto it = images_.find(handle.id);
    return it != images_.end() ? it->second.view : VK_NULL_HANDLE;
}

VkExtent2D VulkanResourceManager::get_image_extent(ImageHandle handle) const {
    auto it = images_.find(handle.id);
    if (it == images_.end()) {
        return VkExtent2D{0, 0};
    }
    return VkExtent2D{it->second.width, it->second.height};
}

VkImageView VulkanResourceManager::get_image_layer_view(ImageHandle handle,
                                                        std::uint32_t layer) const {
    auto it = images_.find(handle.id);
    if (it == images_.end() || layer >= it->second.layer_views.size()) {
        return VK_NULL_HANDLE;
    }
    return it->second.layer_views[layer];
}

std::uint32_t VulkanResourceManager::get_image_array_layers(ImageHandle handle) const {
    auto it = images_.find(handle.id);
    return it != images_.end() ? it->second.array_layers : 1;
}

} // namespace aurore::rhi
