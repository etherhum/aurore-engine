#include "vulkan_resources.hpp"

#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <string>

#include "vulkan_barriers.hpp"
#include "vulkan_format.hpp"

namespace aurore::rhi {

namespace {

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
    if (has_flag(usage, BufferUsage::IndirectBuffer)) {
        flags |= VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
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

// Destroys every view a record owns (never the image itself): the whole-image view, the per-layer
// views and the per-mip views.
void destroy_image_views(VkDevice device, const VulkanImageRecord& record) noexcept {
    for (VkImageView mip_view : record.mip_views) {
        if (mip_view != VK_NULL_HANDLE) {
            vkDestroyImageView(device, mip_view, nullptr);
        }
    }
    for (VkImageView layer_view : record.layer_views) {
        if (layer_view != VK_NULL_HANDLE) {
            vkDestroyImageView(device, layer_view, nullptr);
        }
    }
    if (record.view != VK_NULL_HANDLE) {
        vkDestroyImageView(device, record.view, nullptr);
    }
}

// Owns the image and views a create function makes until the resource table does, so a VK_CHECK
// that throws part-way leaks nothing (ADR-0021 section 8).
class ImageScope {
public:
    ImageScope(VkDevice device, VmaAllocator allocator, const VulkanImageRecord& record) noexcept
        : device_(device), allocator_(allocator), record_(record) {}
    ImageScope(const ImageScope&) = delete;
    ImageScope& operator=(const ImageScope&) = delete;

    // The image now belongs to the resource table; the destructor leaves it alone.
    void keep_image() noexcept {
        keep_image_ = true;
    }

    ~ImageScope() {
        if (!keep_image_) {
            destroy_image_views(device_, record_);
            if (record_.image != VK_NULL_HANDLE) {
                vmaDestroyImage(allocator_, record_.image, record_.allocation);
            }
        }
    }

private:
    VkDevice device_;
    VmaAllocator allocator_;
    const VulkanImageRecord& record_;
    bool keep_image_ = false;
};

// Whether the device can make the sampled image `info` and filter it. Logs why not.
bool supports_sampled_image(VkPhysicalDevice physical_device, const VkImageCreateInfo& info) {
    // The specification lists both formats as mandatory for sampling, linear filtering and
    // storage, but the engine checks instead of assuming.
    VkFormatFeatureFlags required =
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    if ((info.usage & VK_IMAGE_USAGE_STORAGE_BIT) != 0) {
        required |= VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;
    }
    if ((info.usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) != 0) {
        required |= VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    }
    if ((info.usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0) {
        required |= VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
    }
    VkFormatProperties format{};
    vkGetPhysicalDeviceFormatProperties(physical_device, info.format, &format);
    if ((format.optimalTilingFeatures & required) != required) {
        AURORE_LOG_ERROR("RHI",
                         "create_sampled_image: the device does not support VkFormat {} for this "
                         "usage (required features={}, available={}).",
                         static_cast<int>(info.format), required, format.optimalTilingFeatures);
        return false;
    }

    VkImageFormatProperties supported{};
    const VkResult result =
        vkGetPhysicalDeviceImageFormatProperties(physical_device, info.format, info.imageType,
                                                 info.tiling, info.usage, info.flags, &supported);
    if (result == VK_ERROR_FORMAT_NOT_SUPPORTED) {
        AURORE_LOG_ERROR(
            "RHI", "create_sampled_image: VkFormat {} is not supported with usage={} flags={}.",
            static_cast<int>(info.format), info.usage, info.flags);
        return false;
    }
    VK_CHECK(result);
    if (info.extent.width > supported.maxExtent.width ||
        info.extent.height > supported.maxExtent.height ||
        info.extent.depth > supported.maxExtent.depth ||
        info.arrayLayers > supported.maxArrayLayers || info.mipLevels > supported.maxMipLevels) {
        AURORE_LOG_ERROR("RHI",
                         "create_sampled_image: {}x{}x{} with {} layer(s) and {} mip level(s) "
                         "exceeds the supported extent={}x{}x{}, layers={}, mips={}.",
                         info.extent.width, info.extent.height, info.extent.depth, info.arrayLayers,
                         info.mipLevels, supported.maxExtent.width, supported.maxExtent.height,
                         supported.maxExtent.depth, supported.maxArrayLayers,
                         supported.maxMipLevels);
        return false;
    }
    return true;
}

// The copies of the initial data of a sampled image, which starts at offset 0: one per level and
// layer, mip-major then layer-major, tightly packed.
std::vector<VkBufferImageCopy> sampled_image_regions(const SampledImageDesc& desc) {
    std::vector<VkBufferImageCopy> regions;
    regions.reserve(static_cast<std::size_t>(desc.mip_levels) * desc.array_layers);
    VkDeviceSize offset = 0;
    for (std::uint32_t level = 0; level < desc.mip_levels; ++level) {
        const VkExtent3D extent{sampled_image_mip_extent(desc.width, level),
                                sampled_image_mip_extent(desc.height, level),
                                sampled_image_mip_extent(desc.depth, level)};
        for (std::uint32_t layer = 0; layer < desc.array_layers; ++layer) {
            VkBufferImageCopy region{};
            region.bufferOffset = offset;
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, layer, 1};
            region.imageExtent = extent;
            regions.push_back(region);
            offset += static_cast<VkDeviceSize>(extent.width) * extent.height * extent.depth *
                      sampled_image_texel_bytes(desc.format);
        }
    }
    return regions;
}

} // namespace

VulkanResourceManager::VulkanResourceManager(VkInstance instance, VkPhysicalDevice physical_device,
                                             VkDevice device, float max_sampler_anisotropy,
                                             bool memory_budget)
    : physical_device_(physical_device), device_(device) {
    VkFormatProperties uint2_properties{};
    vkGetPhysicalDeviceFormatProperties(physical_device_, VK_FORMAT_R32G32_UINT, &uint2_properties);
    uint2_optimal_features_ = uint2_properties.optimalTilingFeatures;
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical_device_, &properties);
    storage_buffer_offset_alignment_ = properties.limits.minStorageBufferOffsetAlignment;
    buffer_image_granularity_ = properties.limits.bufferImageGranularity;
    max_color_attachments_ = properties.limits.maxColorAttachments;
    max_image_dimension_2d_ = properties.limits.maxImageDimension2D;
    max_image_dimension_3d_ = properties.limits.maxImageDimension3D;
    max_sampler_anisotropy_ =
        std::min(max_sampler_anisotropy, properties.limits.maxSamplerAnisotropy);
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

    if (memory_budget) {
        allocator_info.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
    }
    VK_CHECK(vmaCreateAllocator(&allocator_info, &allocator_));
    const VkPhysicalDeviceMemoryProperties* memory = nullptr;
    vmaGetMemoryProperties(allocator_, &memory);
    in_place_uploads_ = supports_in_place_uploads(*memory);
    AURORE_LOG_INFO("RHI", "VMA allocator initialized (in-place buffer uploads: {}).",
                    in_place_uploads_);

    // T004 / ADR-0021: one shared sampler for all bindless textures (trilinear, repeat, anisotropic
    // when the device enabled samplerAnisotropy). maxLod is unbounded: a texture's view
    // levelCount bounds the levels actually sampled, so one-mip textures are unaffected.
    VkSamplerCreateInfo sampler_info{};
    sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_info.magFilter = VK_FILTER_LINEAR;
    sampler_info.minFilter = VK_FILTER_LINEAR;
    sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler_info.anisotropyEnable = max_sampler_anisotropy_ > 1.0F ? VK_TRUE : VK_FALSE;
    sampler_info.maxAnisotropy = max_sampler_anisotropy_ > 1.0F ? max_sampler_anisotropy_ : 1.0F;
    sampler_info.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    sampler_info.unnormalizedCoordinates = VK_FALSE;
    sampler_info.compareEnable = VK_FALSE;
    sampler_info.compareOp = VK_COMPARE_OP_ALWAYS;
    sampler_info.minLod = 0.0F;
    sampler_info.maxLod = VK_LOD_CLAMP_NONE;

    VK_CHECK(vkCreateSampler(device_, &sampler_info, nullptr, &sampler_));
    AURORE_LOG_INFO("RHI", "Shared bindless sampler created (trilinear, repeat, anisotropy {}).",
                    sampler_info.anisotropyEnable == VK_TRUE
                        ? std::to_string(static_cast<int>(sampler_info.maxAnisotropy)) + "x"
                        : std::string("off"));

    // StaticSampler::LinearClamp: trilinear with an unbounded LOD range, no anisotropy. The shared
    // sampler repeats and would wrap a lookup table at its edges.
    VkSamplerCreateInfo linear_clamp_info = sampler_info;
    linear_clamp_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    linear_clamp_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    linear_clamp_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    linear_clamp_info.anisotropyEnable = VK_FALSE;
    linear_clamp_info.maxAnisotropy = 1.0F;
    VK_CHECK(vkCreateSampler(device_, &linear_clamp_info, nullptr, &linear_clamp_sampler_));

    // StaticSampler::LinearRepeat: the shared sampler without its anisotropy, for tiling noise.
    VkSamplerCreateInfo linear_repeat_info = sampler_info;
    linear_repeat_info.anisotropyEnable = VK_FALSE;
    linear_repeat_info.maxAnisotropy = 1.0F;
    VK_CHECK(vkCreateSampler(device_, &linear_repeat_info, nullptr, &linear_repeat_sampler_));

    // StaticSampler::ShadowCompare (spec 0009 T007): hardware PCF. A sample outside the shadow map
    // reads the greatest depth, so it compares as lit.
    VkSamplerCreateInfo shadow_compare_info = linear_clamp_info;
    shadow_compare_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    shadow_compare_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shadow_compare_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shadow_compare_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shadow_compare_info.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    shadow_compare_info.compareEnable = VK_TRUE;
    shadow_compare_info.compareOp = VK_COMPARE_OP_LESS;
    shadow_compare_info.maxLod = 0.0F;
    VK_CHECK(vkCreateSampler(device_, &shadow_compare_info, nullptr, &shadow_compare_sampler_));
}

VulkanResourceManager::~VulkanResourceManager() {
    for (VkSampler* sampler :
         {&shadow_compare_sampler_, &linear_repeat_sampler_, &linear_clamp_sampler_, &sampler_}) {
        if (*sampler != VK_NULL_HANDLE) {
            vkDestroySampler(device_, *sampler, nullptr);
            *sampler = VK_NULL_HANDLE;
        }
    }

    for (auto& [id, record] : images_) {
        destroy_image_views(device_, record);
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

    for (const auto& [id, allocation] : memories_) {
        vmaFreeMemory(allocator_, allocation);
    }
    memories_.clear();

    if (allocator_ != VK_NULL_HANDLE) {
        vmaDestroyAllocator(allocator_);
        allocator_ = VK_NULL_HANDLE;
    }
}

VulkanResourceManager::VulkanResourceManager(VulkanResourceManager&& other) noexcept
    : physical_device_(other.physical_device_),
      uint2_optimal_features_(other.uint2_optimal_features_),
      max_color_attachments_(other.max_color_attachments_),
      max_image_dimension_2d_(other.max_image_dimension_2d_),
      max_sampler_anisotropy_(other.max_sampler_anisotropy_),
      storage_buffer_offset_alignment_(other.storage_buffer_offset_alignment_),
      buffer_image_granularity_(other.buffer_image_granularity_),
      multi_draw_indirect_(other.multi_draw_indirect_), queue_families_(other.queue_families_),
      shares_queues_(other.shares_queues_), in_place_uploads_(other.in_place_uploads_),
      device_(other.device_), allocator_(other.allocator_), sampler_(other.sampler_),
      linear_clamp_sampler_(other.linear_clamp_sampler_),
      linear_repeat_sampler_(other.linear_repeat_sampler_),
      shadow_compare_sampler_(other.shadow_compare_sampler_),
      next_buffer_id_(other.next_buffer_id_), next_image_id_(other.next_image_id_),
      next_memory_id_(other.next_memory_id_), buffers_(std::move(other.buffers_)),
      images_(std::move(other.images_)), memories_(std::move(other.memories_)) {
    other.allocator_ = VK_NULL_HANDLE;
    other.sampler_ = VK_NULL_HANDLE;
    other.linear_clamp_sampler_ = VK_NULL_HANDLE;
    other.linear_repeat_sampler_ = VK_NULL_HANDLE;
    other.shadow_compare_sampler_ = VK_NULL_HANDLE;
}

VulkanResourceManager& VulkanResourceManager::operator=(VulkanResourceManager&& other) noexcept {
    if (this != &other) {
        this->~VulkanResourceManager();
        physical_device_ = other.physical_device_;
        uint2_optimal_features_ = other.uint2_optimal_features_;
        max_color_attachments_ = other.max_color_attachments_;
        max_image_dimension_2d_ = other.max_image_dimension_2d_;
        max_sampler_anisotropy_ = other.max_sampler_anisotropy_;
        storage_buffer_offset_alignment_ = other.storage_buffer_offset_alignment_;
        buffer_image_granularity_ = other.buffer_image_granularity_;
        multi_draw_indirect_ = other.multi_draw_indirect_;
        queue_families_ = other.queue_families_;
        shares_queues_ = other.shares_queues_;
        in_place_uploads_ = other.in_place_uploads_;
        device_ = other.device_;
        allocator_ = other.allocator_;
        sampler_ = other.sampler_;
        linear_clamp_sampler_ = other.linear_clamp_sampler_;
        linear_repeat_sampler_ = other.linear_repeat_sampler_;
        shadow_compare_sampler_ = other.shadow_compare_sampler_;
        next_buffer_id_ = other.next_buffer_id_;
        next_image_id_ = other.next_image_id_;
        next_memory_id_ = other.next_memory_id_;
        buffers_ = std::move(other.buffers_);
        images_ = std::move(other.images_);
        memories_ = std::move(other.memories_);
        other.allocator_ = VK_NULL_HANDLE;
        other.sampler_ = VK_NULL_HANDLE;
        other.linear_clamp_sampler_ = VK_NULL_HANDLE;
        other.linear_repeat_sampler_ = VK_NULL_HANDLE;
        other.shadow_compare_sampler_ = VK_NULL_HANDLE;
    }
    return *this;
}

VkBufferCreateInfo
VulkanResourceManager::buffer_create_info(const BufferDesc& desc) const noexcept {
    VkBufferCreateInfo buffer_info{};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = desc.size;
    buffer_info.usage = to_vk_buffer_usage(desc.usage);
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (shares_queues_) {
        buffer_info.sharingMode = VK_SHARING_MODE_CONCURRENT;
        buffer_info.queueFamilyIndexCount = static_cast<std::uint32_t>(queue_families_.size());
        buffer_info.pQueueFamilyIndices = queue_families_.data();
    }
    return buffer_info;
}

VkImageCreateInfo VulkanResourceManager::image_create_info(const ImageDesc& desc) const noexcept {
    VkImageCreateInfo image_info{};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.extent.width = desc.width;
    image_info.extent.height = desc.height;
    image_info.extent.depth = 1;
    image_info.mipLevels = 1;
    image_info.arrayLayers = std::max(desc.array_layers, 1U);
    image_info.format = to_vk_format(desc.format);
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    image_info.usage = to_vk_image_usage(desc.usage);
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    share_storage_image(image_info);
    return image_info;
}

void VulkanResourceManager::share_storage_image(VkImageCreateInfo& info) const noexcept {
    if (shares_queues_ && (info.usage & VK_IMAGE_USAGE_STORAGE_BIT) != 0) {
        info.sharingMode = VK_SHARING_MODE_CONCURRENT;
        info.queueFamilyIndexCount = static_cast<std::uint32_t>(queue_families_.size());
        info.pQueueFamilyIndices = queue_families_.data();
    }
}

BufferHandle VulkanResourceManager::create_buffer(const BufferDesc& desc,
                                                  std::uint64_t submission_count) {
    const VkBufferCreateInfo buffer_info = buffer_create_info(desc);

    VmaAllocationCreateInfo alloc_create_info{};
    switch (desc.memory) {
    case MemoryUsage::GpuOnly:
        alloc_create_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        // A buffer that cannot be a copy destination stays unmapped on every device, so that an
        // upload to it fails validation everywhere and not only where this path is unavailable.
        if (in_place_uploads_ && has_flag(desc.usage, BufferUsage::TransferDst)) {
            alloc_create_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                      VMA_ALLOCATION_CREATE_HOST_ACCESS_ALLOW_TRANSFER_INSTEAD_BIT |
                                      VMA_ALLOCATION_CREATE_MAPPED_BIT;
        }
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
    record.created_at_submission = submission_count;

    VK_CHECK(vmaCreateBuffer(allocator_, &buffer_info, &alloc_create_info, &record.buffer,
                             &record.allocation, &record.allocation_info));

    const uint64_t id = next_buffer_id_++;
    buffers_.emplace(id, record);

    return BufferHandle{.id = id};
}

BufferHandle VulkanResourceManager::create_placed_buffer(const BufferDesc& desc,
                                                         const VulkanPlacement& placement,
                                                         std::uint64_t submission_count) {
    const VkBufferCreateInfo buffer_info = buffer_create_info(desc);
    VulkanBufferRecord record{};
    record.size = desc.size;
    record.usage = desc.usage;
    record.created_at_submission = submission_count;
    VK_CHECK(vmaCreateAliasingBuffer2(allocator_,
                                      placed_allocation(memory_requirements(desc), placement),
                                      placement.offset, &buffer_info, &record.buffer));
    const uint64_t id = next_buffer_id_++;
    buffers_.emplace(id, record);
    return BufferHandle{.id = id};
}

MemoryRequirements VulkanResourceManager::to_requirements(const VkMemoryRequirements& needs) const {
    // Whole granularity pages, so a buffer and an image may be neighbours.
    const VkDeviceSize alignment = std::max(needs.alignment, buffer_image_granularity_);
    return {.size = (needs.size + alignment - 1) / alignment * alignment,
            .alignment = alignment,
            .memory_types = needs.memoryTypeBits};
}

MemoryRequirements VulkanResourceManager::memory_requirements(const ImageDesc& desc) const {
    const VkImageCreateInfo image_info = image_create_info(desc);
    VkDeviceImageMemoryRequirements query{};
    query.sType = VK_STRUCTURE_TYPE_DEVICE_IMAGE_MEMORY_REQUIREMENTS;
    query.pCreateInfo = &image_info;
    VkMemoryRequirements2 needs{};
    needs.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2;
    vkGetDeviceImageMemoryRequirements(device_, &query, &needs);
    return to_requirements(needs.memoryRequirements);
}

MemoryRequirements VulkanResourceManager::memory_requirements(const BufferDesc& desc) const {
    const VkBufferCreateInfo buffer_info = buffer_create_info(desc);
    VkDeviceBufferMemoryRequirements query{};
    query.sType = VK_STRUCTURE_TYPE_DEVICE_BUFFER_MEMORY_REQUIREMENTS;
    query.pCreateInfo = &buffer_info;
    VkMemoryRequirements2 needs{};
    needs.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2;
    vkGetDeviceBufferMemoryRequirements(device_, &query, &needs);
    return to_requirements(needs.memoryRequirements);
}

MemoryHandle VulkanResourceManager::create_memory(const MemoryRequirements& requirements) {
    const VkMemoryRequirements needs{.size = requirements.size,
                                     .alignment = requirements.alignment,
                                     .memoryTypeBits = requirements.memory_types};
    VmaAllocationCreateInfo create_info{};
    create_info.flags = VMA_ALLOCATION_CREATE_CAN_ALIAS_BIT;
    create_info.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VK_CHECK(vmaAllocateMemory(allocator_, &needs, &create_info, &allocation, nullptr));
    const uint64_t id = next_memory_id_++;
    memories_.emplace(id, allocation);
    return MemoryHandle{.id = id};
}

void VulkanResourceManager::destroy_memory(MemoryHandle handle) {
    const auto it = memories_.find(handle.id);
    if (it != memories_.end()) {
        vmaFreeMemory(allocator_, it->second);
        memories_.erase(it);
    }
}

VmaAllocation VulkanResourceManager::placed_allocation(const MemoryRequirements& needs,
                                                       const VulkanPlacement& placement) const {
    const auto it = memories_.find(placement.memory.id);
    if (it == memories_.end()) {
        throw std::invalid_argument("placed resource: the memory is not live");
    }
    VmaAllocationInfo info{};
    vmaGetAllocationInfo(allocator_, it->second, &info);
    if (placement.offset % needs.alignment != 0 || placement.offset > info.size ||
        needs.size > info.size - placement.offset ||
        (needs.memory_types & (1U << info.memoryType)) == 0) {
        throw std::invalid_argument("placed resource: it does not fit the memory");
    }
    return it->second;
}

void VulkanResourceManager::destroy_buffer(BufferHandle handle) {
    auto it = buffers_.find(handle.id);
    if (it != buffers_.end()) {
        vmaDestroyBuffer(allocator_, it->second.buffer, it->second.allocation);
        buffers_.erase(it);
    }
}

void VulkanResourceManager::require_uint2_attachment_support() const {
    constexpr VkFormatFeatureFlags required =
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
    if ((uint2_optimal_features_ & required) != required) {
        AURORE_LOG_ERROR("RHI",
                         "R32G32_UINT requires optimal color-attachment/transfer-source "
                         "features (required={}, available={}).",
                         required, uint2_optimal_features_);
        throw std::runtime_error("R32G32_UINT color-attachment/transfer-source unsupported");
    }
}

ImageHandle VulkanResourceManager::create_image(const ImageDesc& desc,
                                                const VulkanPlacement& placement) {
    const VkImageCreateInfo image_info = image_create_info(desc);
    const std::uint32_t array_layers = image_info.arrayLayers;
    const bool is_array = array_layers > 1;

    if (desc.format == Format::R32G32_UINT) {
        require_uint2_attachment_support();
        if (max_color_attachments_ < 2) {
            AURORE_LOG_ERROR("RHI",
                             "RG32 auxiliary images require two color outputs; device "
                             "maxColorAttachments={}. Image creation rejected.",
                             max_color_attachments_);
            throw std::runtime_error("RG32 auxiliary images require two color outputs");
        }

        VkImageFormatProperties supported{};
        const VkResult support_result = vkGetPhysicalDeviceImageFormatProperties(
            physical_device_, image_info.format, image_info.imageType, image_info.tiling,
            image_info.usage, image_info.flags, &supported);
        if (support_result == VK_ERROR_FORMAT_NOT_SUPPORTED) {
            AURORE_LOG_ERROR("RHI", "R32G32_UINT optimal image usage={} is unsupported.",
                             image_info.usage);
            throw std::runtime_error("R32G32_UINT requested image usage unsupported");
        }
        VK_CHECK(support_result);
        if (desc.width == 0 || desc.height == 0 || desc.width > supported.maxExtent.width ||
            desc.height > supported.maxExtent.height || supported.maxExtent.depth < 1 ||
            array_layers > supported.maxArrayLayers || supported.maxMipLevels < 1 ||
            (supported.sampleCounts & image_info.samples) == 0) {
            AURORE_LOG_ERROR("RHI",
                             "R32G32_UINT image {}x{}, layers={}, samples={} exceeds "
                             "supported extent={}x{}x{}, layers={}, mips={}, samples={}.",
                             desc.width, desc.height, array_layers,
                             static_cast<std::uint32_t>(image_info.samples),
                             supported.maxExtent.width, supported.maxExtent.height,
                             supported.maxExtent.depth, supported.maxArrayLayers,
                             supported.maxMipLevels, supported.sampleCounts);
            throw std::runtime_error("R32G32_UINT requested image dimensions/samples unsupported");
        }
    }

    VmaAllocationCreateInfo alloc_create_info{};
    alloc_create_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

    VulkanImageRecord record{};
    record.width = desc.width;
    record.height = desc.height;
    record.format = desc.format;
    record.usage = desc.usage;
    record.array_layers = array_layers;

    ImageScope scope(device_, allocator_, record);
    VmaAllocationInfo alloc_info{};
    if (placement.memory.valid()) {
        VK_CHECK(vmaCreateAliasingImage2(allocator_,
                                         placed_allocation(memory_requirements(desc), placement),
                                         placement.offset, &image_info, &record.image));
    } else {
        VK_CHECK(vmaCreateImage(allocator_, &image_info, &alloc_create_info, &record.image,
                                &record.allocation, &alloc_info));
    }
    if (desc.format == Format::R32G32_UINT && !placement.memory.valid()) {
        AURORE_LOG_INFO("RHI", "RG32 image allocation: bytes={}, extent={}x{}, layers={}.",
                        alloc_info.size, desc.width, desc.height, array_layers);
    }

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
    scope.keep_image();

    return ImageHandle{.id = id};
}

void VulkanResourceManager::retire_image(ImageHandle handle) noexcept {
    const auto it = images_.find(handle.id);
    if (it != images_.end()) {
        it->second.retired = true;
    }
}

const VulkanImageRecord* VulkanResourceManager::find_image(ImageHandle handle) const noexcept {
    const auto it = images_.find(handle.id);
    return it != images_.end() && !it->second.retired ? &it->second : nullptr;
}

void VulkanResourceManager::retire_buffer(BufferHandle handle) noexcept {
    const auto it = buffers_.find(handle.id);
    if (it != buffers_.end()) {
        it->second.retired = true;
    }
}

const VulkanBufferRecord* VulkanResourceManager::find_buffer(BufferHandle handle) const noexcept {
    const auto it = buffers_.find(handle.id);
    return it != buffers_.end() && !it->second.retired ? &it->second : nullptr;
}

void VulkanResourceManager::destroy_image(ImageHandle handle) {
    auto it = images_.find(handle.id);
    if (it != images_.end()) {
        destroy_image_views(device_, it->second);
        vmaDestroyImage(allocator_, it->second.image, it->second.allocation);
        images_.erase(it);
    }
}

ImageHandle VulkanResourceManager::create_texture_image(const TextureDesc& desc, const void* pixels,
                                                        std::size_t size,
                                                        VulkanUploadService& uploads) {
    const ImageHandle image = begin_texture_image(desc);
    if (!image.valid()) {
        return image;
    }
    std::exception_ptr failure;
    try {
        upload_texture_rows(image, 0, pixels, size, uploads);
    } catch (...) {
        failure = std::current_exception();
    }
    if (failure) {
        destroy_image(image); // staging failed before any command used the image
        std::rethrow_exception(failure);
    }
    return image;
}

ImageHandle VulkanResourceManager::begin_texture_image(const TextureDesc& desc) {
    const std::uint32_t width = desc.width;
    const std::uint32_t height = desc.height;
    const std::uint32_t mip_levels = texture_mip_levels(desc);
    const VkFormat vk_format = to_vk_format(desc.format);

    if (width > max_image_dimension_2d_ || height > max_image_dimension_2d_) {
        AURORE_LOG_ERROR("RHI", "create_texture: extent {}x{} exceeds the device limit {}.", width,
                         height, max_image_dimension_2d_);
        return ImageHandle{};
    }
    if (mip_levels > 1) {
        constexpr VkFormatFeatureFlags kRequired =
            VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
            VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        VkFormatProperties format_properties{};
        vkGetPhysicalDeviceFormatProperties(physical_device_, vk_format, &format_properties);
        if ((format_properties.optimalTilingFeatures & kRequired) != kRequired) {
            AURORE_LOG_ERROR("RHI",
                             "create_texture: the device cannot blit/linearly filter format {} for "
                             "a mip chain.",
                             static_cast<int>(vk_format));
            return ImageHandle{};
        }
    }

    // 1. Create the GPU-resident sampled image (R8G8B8A8_SRGB or _UNORM, T004 / ADR-0021).
    VkImageCreateInfo image_info{};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.extent.width = width;
    image_info.extent.height = height;
    image_info.extent.depth = 1;
    image_info.mipLevels = mip_levels;
    image_info.arrayLayers = 1;
    image_info.format = vk_format;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    image_info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                       (mip_levels > 1 ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0U);
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo alloc_create_info{};
    alloc_create_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

    VulkanImageRecord record{};
    record.width = width;
    record.height = height;
    record.format = desc.format;
    record.usage = ImageUsage::Sampled | ImageUsage::TransferDst |
                   (mip_levels > 1 ? ImageUsage::TransferSrc : ImageUsage::None);
    // The range-checked CommandList::transition_image overload reads the level count from here.
    record.mip_levels = mip_levels;

    ImageScope scope(device_, allocator_, record);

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
    view_info.subresourceRange.levelCount = mip_levels;
    view_info.subresourceRange.baseArrayLayer = 0;
    view_info.subresourceRange.layerCount = 1;

    VK_CHECK(vkCreateImageView(device_, &view_info, nullptr, &record.view));

    record.uploaded_rows = 0;
    const uint64_t id = next_image_id_++;
    images_.emplace(id, record);
    scope.keep_image();
    return ImageHandle{.id = id};
}

void VulkanResourceManager::upload_texture_rows(ImageHandle image, std::uint32_t first_row,
                                                const void* pixels, std::size_t size,
                                                VulkanUploadService& uploads) {
    const auto found = images_.find(image.id);
    if (found == images_.end() || found->second.retired || !found->second.uploaded_rows) {
        throw std::invalid_argument("upload_texture_rows: the texture is not waiting for pixels");
    }
    VulkanImageRecord& record = found->second;
    const std::uint32_t width = record.width;
    const std::uint32_t height = record.height;
    const std::uint32_t mip_levels = record.mip_levels;
    const std::size_t row_bytes = std::size_t{width} * 4;
    if (first_row != *record.uploaded_rows || pixels == nullptr || size == 0 ||
        size % row_bytes != 0 || size / row_bytes > height - first_row) {
        throw std::invalid_argument("upload_texture_rows: rows must be whole, in order and inside "
                                    "the texture");
    }
    const auto rows = static_cast<std::uint32_t>(size / row_bytes);

    // Nothing can fail once the pixels are staged.
    const VulkanUploadService::Staged staged = uploads.stage(pixels, size);
    const VkCommandBuffer cmd = staged.commands;
    if (first_row == 0) {
        const VkImageMemoryBarrier2 to_transfer_dst =
            make_image_barrier(record.image, ResourceState::Undefined, ResourceState::TransferDst,
                               VK_IMAGE_ASPECT_COLOR_BIT, 0, mip_levels);
        cmd_pipeline_barrier2(cmd, {&to_transfer_dst, 1});
    }

    VkBufferImageCopy copy_region{};
    copy_region.bufferOffset = staged.offset;
    copy_region.bufferRowLength = 0;
    copy_region.bufferImageHeight = 0;
    copy_region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy_region.imageSubresource.mipLevel = 0;
    copy_region.imageSubresource.baseArrayLayer = 0;
    copy_region.imageSubresource.layerCount = 1;
    copy_region.imageOffset = {0, static_cast<std::int32_t>(first_row), 0};
    copy_region.imageExtent = {width, rows, 1};
    vkCmdCopyBufferToImage(cmd, staged.buffer, record.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           1, &copy_region);
    record.uploaded_rows = first_row + rows;
    if (first_row + rows < height) {
        return; // stays in TransferDst for the next rows
    }
    record.uploaded_rows.reset();

    // Mip chain: level i-1 becomes the blit source (TransferDst -> TransferSrc), level i the
    // destination (already TransferDst). Every source level then goes to ShaderReadOnly; the last
    // level was only ever a destination.
    for (std::uint32_t level = 1; level < mip_levels; ++level) {
        const VkImageMemoryBarrier2 to_transfer_src =
            make_image_barrier(record.image, ResourceState::TransferDst, ResourceState::TransferSrc,
                               VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 1);
        cmd_pipeline_barrier2(cmd, {&to_transfer_src, 1});

        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, 1};
        blit.srcOffsets[1] = {static_cast<std::int32_t>(std::max(1U, width >> (level - 1))),
                              static_cast<std::int32_t>(std::max(1U, height >> (level - 1))), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
        blit.dstOffsets[1] = {static_cast<std::int32_t>(std::max(1U, width >> level)),
                              static_cast<std::int32_t>(std::max(1U, height >> level)), 1};
        vkCmdBlitImage(cmd, record.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, record.image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);

        const VkImageMemoryBarrier2 source_to_read = make_image_barrier(
            record.image, ResourceState::TransferSrc, ResourceState::ShaderReadOnly,
            VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 1);
        cmd_pipeline_barrier2(cmd, {&source_to_read, 1});
    }
    const VkImageMemoryBarrier2 last_to_read =
        make_image_barrier(record.image, ResourceState::TransferDst, ResourceState::ShaderReadOnly,
                           VK_IMAGE_ASPECT_COLOR_BIT, mip_levels - 1, 1);
    cmd_pipeline_barrier2(cmd, {&last_to_read, 1});
}

ImageHandle VulkanResourceManager::create_sampled_image(const SampledImageDesc& desc,
                                                        const void* data, std::size_t size,
                                                        VulkanUploadService& uploads) {
    const VkFormat vk_format = to_vk_format(desc.format);
    const bool upload = size > 0;
    const std::uint32_t width = desc.width;
    const std::uint32_t height = desc.height;
    const std::uint32_t layers = desc.array_layers;
    const std::uint32_t mips = desc.mip_levels;
    // 0035:T001: depth > 1 is a 3D image (one layer, one mip, validated by
    // sampled_image_desc_error).
    const std::uint32_t depth = desc.depth;
    const bool volume = depth > 1;

    if (width > max_image_dimension_2d_ || height > max_image_dimension_2d_) {
        AURORE_LOG_ERROR("RHI", "create_sampled_image: extent {}x{} exceeds the device limit {}.",
                         width, height, max_image_dimension_2d_);
        return ImageHandle{};
    }
    // 0036:T002c: kMaxVolumeExtent (2048) exceeds the specification's guaranteed
    // maxImageDimension3D (256), so a 3D image is also checked against the device's limit.
    if (volume && (width > max_image_dimension_3d_ || height > max_image_dimension_3d_ ||
                   depth > max_image_dimension_3d_)) {
        AURORE_LOG_ERROR("RHI",
                         "create_sampled_image: 3D extent {}x{}x{} exceeds the device limit {}.",
                         width, height, depth, max_image_dimension_3d_);
        return ImageHandle{};
    }

    const ImageUsage usage = upload ? desc.usage | ImageUsage::TransferDst : desc.usage;

    VkImageCreateInfo image_info{};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.flags = desc.cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0U;
    image_info.imageType = volume ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    image_info.extent = {width, height, depth};
    image_info.mipLevels = mips;
    image_info.arrayLayers = layers;
    image_info.format = vk_format;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    image_info.usage = to_vk_image_usage(usage);
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    share_storage_image(image_info);

    if (!supports_sampled_image(physical_device_, image_info)) {
        return ImageHandle{};
    }

    VulkanImageRecord record{};
    record.width = width;
    record.height = height;
    record.format = desc.format;
    record.usage = usage;
    record.array_layers = layers;
    record.cube = desc.cube;
    record.mip_levels = mips;
    record.depth = depth;

    ImageScope scope(device_, allocator_, record);

    VmaAllocationCreateInfo alloc_create_info{};
    alloc_create_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VmaAllocationInfo alloc_info{};
    VK_CHECK(vmaCreateImage(allocator_, &image_info, &alloc_create_info, &record.image,
                            &record.allocation, &alloc_info));

    // The whole-image view: a 3D view for a 3D image, a cube view for a cube, a 2D-array view for
    // other multi-layer images.
    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = record.image;
    view_info.viewType = volume       ? VK_IMAGE_VIEW_TYPE_3D
                         : desc.cube  ? VK_IMAGE_VIEW_TYPE_CUBE
                         : layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                                      : VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = vk_format;
    view_info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers};
    VK_CHECK(vkCreateImageView(device_, &view_info, nullptr, &record.view));

    // One 2D-array view per mip level over every layer (the storage targets of the compute side);
    // a 3D image (one level) gets one 3D view of mip 0 instead.
    record.mip_views.reserve(mips);
    for (std::uint32_t level = 0; level < mips; ++level) {
        VkImageViewCreateInfo mip_view_info = view_info;
        mip_view_info.viewType = volume ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        mip_view_info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, level, 1, 0, layers};
        VkImageView mip_view = VK_NULL_HANDLE;
        VK_CHECK(vkCreateImageView(device_, &mip_view_info, nullptr, &mip_view));
        record.mip_views.push_back(mip_view);
    }

    const uint64_t id = next_image_id_++;
    if (!upload) {
        images_.emplace(id, record);
        scope.keep_image();
        return ImageHandle{.id = id};
    }

    // Every step that can fail comes before the first recorded command.
    std::vector<VkBufferImageCopy> regions = sampled_image_regions(desc);
    const VulkanUploadService::Staged staged = uploads.stage(data, size);
    const VkCommandBuffer cmd = staged.commands;
    images_.emplace(id, record);
    scope.keep_image();

    for (VkBufferImageCopy& region : regions) {
        region.bufferOffset += staged.offset;
    }

    const VkImageMemoryBarrier2 to_transfer_dst =
        make_image_barrier(record.image, ResourceState::Undefined, ResourceState::TransferDst,
                           VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers);
    cmd_pipeline_barrier2(cmd, {&to_transfer_dst, 1});
    vkCmdCopyBufferToImage(cmd, staged.buffer, record.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           static_cast<std::uint32_t>(regions.size()), regions.data());
    const VkImageMemoryBarrier2 to_shader_read =
        make_image_barrier(record.image, ResourceState::TransferDst, ResourceState::ShaderReadOnly,
                           VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers);
    cmd_pipeline_barrier2(cmd, {&to_shader_read, 1});
    return ImageHandle{.id = id};
}

void VulkanResourceManager::upload_buffer_data(BufferHandle buffer, std::size_t offset,
                                               const void* data, std::size_t size,
                                               VulkanUploadService& uploads) {
    const VulkanBufferRecord* record = find_buffer(buffer);
    if (record == nullptr) {
        throw std::invalid_argument("upload_buffer_data: buffer is not live");
    }
    validate_buffer_upload(record->size, offset, data, size);
    if (size == 0) {
        return;
    }

    // Both kinds are persistently mapped; VMA leaves the pointer null when it chose memory the host
    // cannot see. The host write is visible to every later submission.
    void* const mapped = record->allocation_info.pMappedData;
    const bool in_place = record->memory == MemoryUsage::GpuOnly && mapped != nullptr &&
                          record->created_at_submission == uploads.submission_count();
    if (record->memory == MemoryUsage::CpuToGpu || in_place) {
        std::memcpy(static_cast<std::byte*>(mapped) + offset, data, size);
        VK_CHECK(vmaFlushAllocation(allocator_, record->allocation, offset, size));
        return;
    }
    uploads.upload_buffer(record->buffer, offset, data, size);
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
