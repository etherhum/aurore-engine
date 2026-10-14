#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/types.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>
#include <vk_mem_alloc.h>

#include "vulkan_common.hpp"

namespace aurore::rhi {

struct VulkanBufferRecord {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VmaAllocationInfo allocation_info{};
    std::size_t size = 0;
    BufferUsage usage = BufferUsage::None;
    MemoryUsage memory = MemoryUsage::GpuOnly;
};

struct VulkanImageRecord {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    Format format = Format::Undefined;
    ImageUsage usage = ImageUsage::None;
    bool retired = false;

    // Spec 0009 T006: when array_layers > 1, `view` above is the "whole
    // array" view (VK_IMAGE_VIEW_TYPE_2D_ARRAY, layerCount =
    // array_layers, for sampling all layers), and `layer_views` holds
    // one single-layer view per layer (for rendering into one layer at
    // a time, e.g. one shadow cascade). Empty for array_layers == 1
    // (single-layer images keep using `view` only, unchanged from
    // before this field existed).
    std::uint32_t array_layers = 1;
    std::vector<VkImageView> layer_views;
};

class VulkanResourceManager {
public:
    VulkanResourceManager(VkInstance instance, VkPhysicalDevice physical_device, VkDevice device);
    ~VulkanResourceManager();

    VulkanResourceManager(const VulkanResourceManager&) = delete;
    VulkanResourceManager& operator=(const VulkanResourceManager&) = delete;
    VulkanResourceManager(VulkanResourceManager&& other) noexcept;
    VulkanResourceManager& operator=(VulkanResourceManager&& other) noexcept;

    [[nodiscard]] BufferHandle create_buffer(const BufferDesc& desc);
    void destroy_buffer(BufferHandle handle);

    [[nodiscard]] ImageHandle create_image(const ImageDesc& desc);
    void destroy_image(ImageHandle handle);
    void retire_image(ImageHandle handle) noexcept;

    // Backend-only, immediate-call observer; never retain across resource mutations.
    [[nodiscard]] const VulkanImageRecord* find_image(ImageHandle handle) const noexcept;
    void require_uint2_attachment_support() const;

    void upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                            std::size_t size, VkQueue queue, uint32_t queue_family_index);

    // Creates a VK_FORMAT_R8G8B8A8_SRGB sampled image and uploads `pixels`
    // (tightly packed RGBA8, `width` * `height` * 4 bytes) via a staging
    // buffer + one-time command buffer, transitioning
    // Undefined -> TransferDstOptimal -> ShaderReadOnlyOptimal (T004).
    // Mirrors upload_buffer_data's synchronous staging pattern.
    [[nodiscard]] ImageHandle create_texture_image(std::uint32_t width, std::uint32_t height,
                                                   const void* pixels, std::size_t size,
                                                   VkQueue queue, uint32_t queue_family_index);

    // One shared sampler (linear filtering, repeat addressing, no
    // anisotropy) — sufficient while only a handful of textures exist.
    [[nodiscard]] VkSampler sampler() const noexcept {
        return sampler_;
    }

    [[nodiscard]] VkBuffer get_buffer(BufferHandle handle) const;
    [[nodiscard]] VkImage get_image(ImageHandle handle) const;
    [[nodiscard]] VkImageView get_image_view(ImageHandle handle) const;

    // Spec 0012-editor-shell T003: the image's own width/height, needed
    // by begin_offscreen_rendering (unlike the swapchain-color/depth
    // paths, whose extent is already known via VulkanCommandList's own
    // extent_/the shadow cascade's fixed `resolution` parameter).
    [[nodiscard]] VkExtent2D get_image_extent(ImageHandle handle) const;

    // Spec 0009 T006: returns the single-layer view for one layer of an
    // image array created with ImageDesc::array_layers > 1 (used by
    // begin_shadow_rendering to render into one shadow cascade at a
    // time). Returns VK_NULL_HANDLE if the handle is unknown or `layer`
    // is out of range.
    [[nodiscard]] VkImageView get_image_layer_view(ImageHandle handle, std::uint32_t layer) const;

    // Spec 0009 T006: number of array layers the image was created
    // with (1 for every pre-existing single-layer image). Used by
    // CommandList::transition_image to barrier the whole array at once
    // (a coarser, whole-resource transition — per-layer transitions are
    // the render graph's job, spec 0009 T008, not this raw primitive).
    [[nodiscard]] std::uint32_t get_image_array_layers(ImageHandle handle) const;

    [[nodiscard]] VmaAllocator allocator() const noexcept {
        return allocator_;
    }

private:
    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkFormatFeatureFlags uint2_optimal_features_ = 0;
    std::uint32_t max_color_attachments_ = 0;
    VkDevice device_ = VK_NULL_HANDLE;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;

    std::uint64_t next_buffer_id_ = 1;
    std::uint64_t next_image_id_ = 1;
    std::unordered_map<std::uint64_t, VulkanBufferRecord> buffers_;
    std::unordered_map<std::uint64_t, VulkanImageRecord> images_;
};

} // namespace aurore::rhi
