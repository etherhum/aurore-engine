#include "vulkan_resources.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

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
    case Format::R32G32_UINT:
        return VK_FORMAT_R32G32_UINT;
    case Format::R16G16B16A16_SFLOAT:
        return VK_FORMAT_R16G16B16A16_SFLOAT;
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
        // A storage buffer may be the copy source of Device::bind_environment_diffuse, whose
        // contract asks only for StorageBuffer usage (0035:T002b).
        flags |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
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

// Owns every Vulkan object create_texture_image creates until the upload has succeeded, so a
// VK_CHECK that throws part-way leaks neither the image, its view, the staging buffer, the
// command pool nor the fence (ADR-0021 section 8: no failure path leaks an image). The members
// are references to the function's locals; a handle the success path destroyed itself is null.
class TextureUploadScope {
public:
    TextureUploadScope(VkDevice device, VmaAllocator allocator, VulkanImageRecord& record,
                       VkBuffer& staging_buffer, VmaAllocation& staging_allocation,
                       VkCommandPool& pool, VkFence& fence) noexcept
        : device_(device), allocator_(allocator), record_(record), staging_buffer_(staging_buffer),
          staging_allocation_(staging_allocation), pool_(pool), fence_(fence) {}
    TextureUploadScope(const TextureUploadScope&) = delete;
    TextureUploadScope& operator=(const TextureUploadScope&) = delete;

    // The image now belongs to the resource table; the destructor leaves it alone.
    void keep_image() noexcept {
        keep_image_ = true;
    }

    ~TextureUploadScope() {
        if (fence_ != VK_NULL_HANDLE) {
            vkDestroyFence(device_, fence_, nullptr);
        }
        if (pool_ != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device_, pool_, nullptr);
        }
        if (staging_buffer_ != VK_NULL_HANDLE) {
            vmaDestroyBuffer(allocator_, staging_buffer_, staging_allocation_);
        }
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
    VulkanImageRecord& record_;
    VkBuffer& staging_buffer_;
    VmaAllocation& staging_allocation_;
    VkCommandPool& pool_;
    VkFence& fence_;
    bool keep_image_ = false;
};

} // namespace

VulkanResourceManager::VulkanResourceManager(VkInstance instance, VkPhysicalDevice physical_device,
                                             VkDevice device, float max_sampler_anisotropy)
    : physical_device_(physical_device), device_(device) {
    VkFormatProperties uint2_properties{};
    vkGetPhysicalDeviceFormatProperties(physical_device_, VK_FORMAT_R32G32_UINT, &uint2_properties);
    uint2_optimal_features_ = uint2_properties.optimalTilingFeatures;
    VkFormatProperties rgba16f_properties{};
    vkGetPhysicalDeviceFormatProperties(physical_device_, VK_FORMAT_R16G16B16A16_SFLOAT,
                                        &rgba16f_properties);
    rgba16f_optimal_features_ = rgba16f_properties.optimalTilingFeatures;
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical_device_, &properties);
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

    VK_CHECK(vmaCreateAllocator(&allocator_info, &allocator_));
    AURORE_LOG_INFO("RHI", "VMA allocator initialized.");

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

    // ADR-0023 section 4: the environment bindings (7 and 8) are sampled clamp-to-edge. Trilinear
    // with an unbounded LOD range (the cube's mip levels bound it), no anisotropy.
    VkSamplerCreateInfo environment_sampler_info = sampler_info;
    environment_sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    environment_sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    environment_sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    environment_sampler_info.anisotropyEnable = VK_FALSE;
    environment_sampler_info.maxAnisotropy = 1.0F;
    VK_CHECK(vkCreateSampler(device_, &environment_sampler_info, nullptr, &environment_sampler_));
}

VulkanResourceManager::~VulkanResourceManager() {
    if (environment_sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device_, environment_sampler_, nullptr);
        environment_sampler_ = VK_NULL_HANDLE;
    }
    if (sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device_, sampler_, nullptr);
        sampler_ = VK_NULL_HANDLE;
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

    if (allocator_ != VK_NULL_HANDLE) {
        vmaDestroyAllocator(allocator_);
        allocator_ = VK_NULL_HANDLE;
    }
}

VulkanResourceManager::VulkanResourceManager(VulkanResourceManager&& other) noexcept
    : physical_device_(other.physical_device_),
      uint2_optimal_features_(other.uint2_optimal_features_),
      rgba16f_optimal_features_(other.rgba16f_optimal_features_),
      max_color_attachments_(other.max_color_attachments_),
      max_image_dimension_2d_(other.max_image_dimension_2d_),
      max_sampler_anisotropy_(other.max_sampler_anisotropy_),
      multi_draw_indirect_(other.multi_draw_indirect_), device_(other.device_),
      allocator_(other.allocator_), sampler_(other.sampler_),
      environment_sampler_(other.environment_sampler_), next_buffer_id_(other.next_buffer_id_),
      next_image_id_(other.next_image_id_), buffers_(std::move(other.buffers_)),
      images_(std::move(other.images_)) {
    other.allocator_ = VK_NULL_HANDLE;
    other.sampler_ = VK_NULL_HANDLE;
    other.environment_sampler_ = VK_NULL_HANDLE;
}

VulkanResourceManager& VulkanResourceManager::operator=(VulkanResourceManager&& other) noexcept {
    if (this != &other) {
        this->~VulkanResourceManager();
        physical_device_ = other.physical_device_;
        uint2_optimal_features_ = other.uint2_optimal_features_;
        rgba16f_optimal_features_ = other.rgba16f_optimal_features_;
        max_color_attachments_ = other.max_color_attachments_;
        max_image_dimension_2d_ = other.max_image_dimension_2d_;
        max_sampler_anisotropy_ = other.max_sampler_anisotropy_;
        multi_draw_indirect_ = other.multi_draw_indirect_;
        device_ = other.device_;
        allocator_ = other.allocator_;
        sampler_ = other.sampler_;
        environment_sampler_ = other.environment_sampler_;
        next_buffer_id_ = other.next_buffer_id_;
        next_image_id_ = other.next_image_id_;
        buffers_ = std::move(other.buffers_);
        images_ = std::move(other.images_);
        other.allocator_ = VK_NULL_HANDLE;
        other.sampler_ = VK_NULL_HANDLE;
        other.environment_sampler_ = VK_NULL_HANDLE;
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

    VmaAllocationInfo alloc_info{};
    VK_CHECK(vmaCreateImage(allocator_, &image_info, &alloc_create_info, &record.image,
                            &record.allocation, &alloc_info));
    if (desc.format == Format::R32G32_UINT) {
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
                                                        std::size_t size, VkQueue queue,
                                                        uint32_t queue_family_index) {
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

    VkBuffer staging_buffer = VK_NULL_HANDLE;
    VmaAllocation staging_allocation = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    TextureUploadScope scope(device_, allocator_, record, staging_buffer, staging_allocation, pool,
                             fence);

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

    VmaAllocationInfo staging_alloc_result{};

    VK_CHECK(vmaCreateBuffer(allocator_, &staging_buffer_info, &staging_alloc_info, &staging_buffer,
                             &staging_allocation, &staging_alloc_result));

    std::memcpy(staging_alloc_result.pMappedData, pixels, size);
    VK_CHECK(vmaFlushAllocation(allocator_, staging_allocation, 0, VK_WHOLE_SIZE));

    // 3. One-time command buffer: transition to TransferDst, copy, then
    // transition to ShaderReadOnly — same synchronous fence-wait pattern
    // as upload_buffer_data.
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = queue_family_index;

    // `pool` is destroyed by the scope on a failure after this point.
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
        make_image_barrier(record.image, ResourceState::Undefined, ResourceState::TransferDst,
                           VK_IMAGE_ASPECT_COLOR_BIT, 0, mip_levels);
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

    VK_CHECK(vkEndCommandBuffer(cmd));

    VkSubmitInfo submit_info{};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &cmd;

    VkFenceCreateInfo fence_info{};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    // `fence` is destroyed by the scope on a failure after this point.
    VK_CHECK(vkCreateFence(device_, &fence_info, nullptr, &fence));

    VK_CHECK(vkQueueSubmit(queue, 1, &submit_info, fence));
    VK_CHECK(vkWaitForFences(device_, 1, &fence, VK_TRUE, std::numeric_limits<uint64_t>::max()));

    // Success: the fence, pool and staging buffer are released here (the scope then sees null).
    vkDestroyFence(device_, fence, nullptr);
    fence = VK_NULL_HANDLE;
    vkDestroyCommandPool(device_, pool, nullptr);
    pool = VK_NULL_HANDLE;
    vmaDestroyBuffer(allocator_, staging_buffer, staging_allocation);
    staging_buffer = VK_NULL_HANDLE;

    const uint64_t id = next_image_id_++;
    images_.emplace(id, record);
    scope.keep_image();

    return ImageHandle{.id = id};
}

ImageHandle VulkanResourceManager::create_sampled_image(const SampledImageDesc& desc,
                                                        const void* data, std::size_t size,
                                                        VkQueue queue,
                                                        uint32_t queue_family_index) {
    const VkFormat vk_format = to_vk_format(desc.format);
    const bool upload = size > 0;
    const bool storage = has_flag(desc.usage, ImageUsage::Storage);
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

    // Format features of the requested usage (the specification lists RGBA16F as mandatory for
    // sampling, linear filtering and storage, but the engine checks instead of assuming).
    VkFormatFeatureFlags required =
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    VkImageUsageFlags usage_flags = VK_IMAGE_USAGE_SAMPLED_BIT;
    ImageUsage usage = ImageUsage::Sampled;
    if (storage) {
        required |= VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;
        usage_flags |= VK_IMAGE_USAGE_STORAGE_BIT;
        usage = usage | ImageUsage::Storage;
    }
    if (upload || has_flag(desc.usage, ImageUsage::TransferDst)) {
        required |= VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
        usage_flags |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        usage = usage | ImageUsage::TransferDst;
    }
    if (has_flag(desc.usage, ImageUsage::TransferSrc)) {
        required |= VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
        usage_flags |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        usage = usage | ImageUsage::TransferSrc;
    }
    if ((rgba16f_optimal_features_ & required) != required) {
        AURORE_LOG_ERROR("RHI",
                         "create_sampled_image: the device does not support R16G16B16A16_SFLOAT "
                         "for this usage (required features={}, available={}).",
                         required, rgba16f_optimal_features_);
        return ImageHandle{};
    }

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
    image_info.usage = usage_flags;
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkImageFormatProperties supported{};
    const VkResult support_result = vkGetPhysicalDeviceImageFormatProperties(
        physical_device_, image_info.format, image_info.imageType, image_info.tiling,
        image_info.usage, image_info.flags, &supported);
    if (support_result == VK_ERROR_FORMAT_NOT_SUPPORTED) {
        AURORE_LOG_ERROR("RHI",
                         "create_sampled_image: R16G16B16A16_SFLOAT is not supported with "
                         "usage={} flags={}.",
                         image_info.usage, image_info.flags);
        return ImageHandle{};
    }
    VK_CHECK(support_result);
    if (width > supported.maxExtent.width || height > supported.maxExtent.height ||
        depth > supported.maxExtent.depth || layers > supported.maxArrayLayers ||
        mips > supported.maxMipLevels) {
        AURORE_LOG_ERROR("RHI",
                         "create_sampled_image: {}x{}x{} with {} layer(s) and {} mip level(s) "
                         "exceeds the supported extent={}x{}x{}, layers={}, mips={}.",
                         width, height, depth, layers, mips, supported.maxExtent.width,
                         supported.maxExtent.height, supported.maxExtent.depth,
                         supported.maxArrayLayers, supported.maxMipLevels);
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

    VkBuffer staging_buffer = VK_NULL_HANDLE;
    VmaAllocation staging_allocation = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    TextureUploadScope scope(device_, allocator_, record, staging_buffer, staging_allocation, pool,
                             fence);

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

    if (upload) {
        VkBufferCreateInfo staging_buffer_info{};
        staging_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        staging_buffer_info.size = size;
        staging_buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        staging_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo staging_alloc_info{};
        staging_alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        staging_alloc_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                   VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo staging_alloc_result{};
        VK_CHECK(vmaCreateBuffer(allocator_, &staging_buffer_info, &staging_alloc_info,
                                 &staging_buffer, &staging_allocation, &staging_alloc_result));
        std::memcpy(staging_alloc_result.pMappedData, data, size);
        VK_CHECK(vmaFlushAllocation(allocator_, staging_allocation, 0, VK_WHOLE_SIZE));

        // One copy region per (level, layer), mip-major then layer-major, tightly packed.
        std::vector<VkBufferImageCopy> regions;
        regions.reserve(static_cast<std::size_t>(mips) * layers);
        VkDeviceSize offset = 0;
        for (std::uint32_t level = 0; level < mips; ++level) {
            const std::uint32_t level_width = sampled_image_mip_extent(width, level);
            const std::uint32_t level_height = sampled_image_mip_extent(height, level);
            for (std::uint32_t layer = 0; layer < layers; ++layer) {
                VkBufferImageCopy region{};
                region.bufferOffset = offset;
                region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, layer, 1};
                const std::uint32_t level_depth = sampled_image_mip_extent(depth, level);
                region.imageExtent = {level_width, level_height, level_depth};
                regions.push_back(region);
                offset += static_cast<VkDeviceSize>(level_width) * level_height * level_depth *
                          kSampledImageTexelBytes;
            }
        }

        VkCommandPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pool_info.queueFamilyIndex = queue_family_index;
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
            make_image_barrier(record.image, ResourceState::Undefined, ResourceState::TransferDst,
                               VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers);
        cmd_pipeline_barrier2(cmd, {&to_transfer_dst, 1});
        vkCmdCopyBufferToImage(cmd, staging_buffer, record.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<std::uint32_t>(regions.size()), regions.data());
        const VkImageMemoryBarrier2 to_shader_read = make_image_barrier(
            record.image, ResourceState::TransferDst, ResourceState::ShaderReadOnly,
            VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers);
        cmd_pipeline_barrier2(cmd, {&to_shader_read, 1});
        VK_CHECK(vkEndCommandBuffer(cmd));

        VkSubmitInfo submit_info{};
        submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &cmd;
        VkFenceCreateInfo fence_info{};
        fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VK_CHECK(vkCreateFence(device_, &fence_info, nullptr, &fence));
        VK_CHECK(vkQueueSubmit(queue, 1, &submit_info, fence));
        VK_CHECK(
            vkWaitForFences(device_, 1, &fence, VK_TRUE, std::numeric_limits<uint64_t>::max()));

        vkDestroyFence(device_, fence, nullptr);
        fence = VK_NULL_HANDLE;
        vkDestroyCommandPool(device_, pool, nullptr);
        pool = VK_NULL_HANDLE;
        vmaDestroyBuffer(allocator_, staging_buffer, staging_allocation);
        staging_buffer = VK_NULL_HANDLE;
    }

    const uint64_t id = next_image_id_++;
    images_.emplace(id, record);
    scope.keep_image();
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
