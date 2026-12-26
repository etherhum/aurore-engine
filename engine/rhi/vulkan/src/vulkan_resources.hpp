#pragma once

#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/types.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>
#include <vk_mem_alloc.h>

#include "vulkan_common.hpp"
#include "vulkan_upload_service.hpp"

namespace aurore::rhi {

struct VulkanBufferRecord {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VmaAllocationInfo allocation_info{};
    std::size_t size = 0;
    BufferUsage usage = BufferUsage::None;
    MemoryUsage memory = MemoryUsage::GpuOnly;
    // Set by VulkanDevice::destroy_buffer while the deferred destruction waits for the frames in
    // flight: find_buffer then refuses the handle, so no new descriptor can name it (0035:T001).
    bool retired = false;
    // Uploads write a mapped GpuOnly buffer in place until the first queue submission after its
    // creation (VulkanUploadService::submission_count() has moved past this value): no GPU work can
    // name the buffer before that (0044:T005).
    std::uint64_t created_at_submission = 0;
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

    // 0024:T001 (Device::create_sampled_image): `view` is then the whole-image view (a cube view
    // when `cube`, a 2D-array view for other multi-layer images) over every mip level and layer,
    // and `mip_views` holds one 2D-array view per mip level covering every layer (the storage
    // targets of the compute jobs, 0024:T001a). `cube` is false and `mip_views` empty for every
    // other image, which is how a compute job tells a sampled image from the rest;
    // `mip_levels` is the real level count of textures and sampled images (1 for the rest).
    bool cube = false;
    std::uint32_t mip_levels = 1;
    std::vector<VkImageView> mip_views;

    // 0035:T001: the depth of a 3D sampled image (SampledImageDesc::depth > 1), 1 for every other
    // image. A 3D image has one layer and one mip level; `view` is then a 3D view and `mip_views`
    // holds one more 3D view of mip 0 (the storage target of the compute side).
    std::uint32_t depth = 1;

    // A texture of begin_texture_image whose pixels are still arriving: the rows of level 0
    // uploaded so far. Absent for every other image.
    std::optional<std::uint32_t> uploaded_rows;
};

// Where a resource lies in a block of create_memory().
struct VulkanPlacement {
    MemoryHandle memory;
    VkDeviceSize offset = 0;
};

class VulkanResourceManager {
public:
    // `max_sampler_anisotropy` > 1 enables anisotropic filtering on the shared sampler (the
    // device must have been created with samplerAnisotropy); 0 or 1 keeps it off.
    VulkanResourceManager(VkInstance instance, VkPhysicalDevice physical_device, VkDevice device,
                          float max_sampler_anisotropy, bool memory_budget);
    ~VulkanResourceManager();

    VulkanResourceManager(const VulkanResourceManager&) = delete;
    VulkanResourceManager& operator=(const VulkanResourceManager&) = delete;
    VulkanResourceManager(VulkanResourceManager&& other) noexcept;
    VulkanResourceManager& operator=(VulkanResourceManager&& other) noexcept;

    // `submission_count` is the upload service's at this moment.
    [[nodiscard]] BufferHandle create_buffer(const BufferDesc& desc,
                                             std::uint64_t submission_count);
    [[nodiscard]] BufferHandle create_placed_buffer(const BufferDesc& desc,
                                                    const VulkanPlacement& placement,
                                                    std::uint64_t submission_count);
    void destroy_buffer(BufferHandle handle);
    void retire_buffer(BufferHandle handle) noexcept;

    // In its own allocation, or placed in a block.
    [[nodiscard]] ImageHandle create_image(const ImageDesc& desc,
                                           const VulkanPlacement& placement = {});
    void destroy_image(ImageHandle handle);
    void retire_image(ImageHandle handle) noexcept;

    // Device::create_memory (ADR-0044 Decision 1). A placed resource has no allocation of its own.
    [[nodiscard]] MemoryRequirements memory_requirements(const ImageDesc& desc) const;
    [[nodiscard]] MemoryRequirements memory_requirements(const BufferDesc& desc) const;
    [[nodiscard]] MemoryHandle create_memory(const MemoryRequirements& requirements);
    void destroy_memory(MemoryHandle handle);

    // Backend-only, immediate-call observer; never retain across resource mutations.
    [[nodiscard]] const VulkanImageRecord* find_image(ImageHandle handle) const noexcept;
    // The same for a live buffer (nullptr for an unknown, retired or destroyed handle).
    [[nodiscard]] const VulkanBufferRecord* find_buffer(BufferHandle handle) const noexcept;
    void require_uint2_attachment_support() const;

    [[nodiscard]] std::size_t storage_buffer_offset_alignment() const noexcept {
        return storage_buffer_offset_alignment_;
    }

    // Whether the logical device enabled multiDrawIndirect (ADR-0037 section 8); the command lists
    // read it for draw_indexed_indirect. Set once by the device after creation.
    void set_multi_draw_indirect(bool enabled) noexcept {
        multi_draw_indirect_ = enabled;
    }
    [[nodiscard]] bool multi_draw_indirect() const noexcept {
        return multi_draw_indirect_;
    }

    // Creates every buffer and storage image from here on for both queue families, so neither needs
    // ownership transfers. The other images stay with the first family: sharing an attachment may
    // cost its compression.
    void share_queue_families(std::uint32_t graphics, std::uint32_t compute) noexcept {
        queue_families_ = {graphics, compute};
        shares_queues_ = true;
    }

    // Writes mapped CpuToGpu memory directly, a GpuOnly buffer the GPU has not seen yet in place
    // when its memory allows it, and any other buffer through `uploads`.
    void upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                            std::size_t size, VulkanUploadService& uploads);

    // Creates a sampled RGBA8 image in `desc.format` (R8G8B8A8_SRGB or _UNORM, validated by the
    // caller with texture_desc_error) with `texture_mip_levels(desc)` levels, uploads `pixels`
    // (tightly packed, `size` bytes) with `uploads` and, when more than one level is requested,
    // fills the chain with a linear blit chain (each level is filtered in the image's own format,
    // so sRGB images are filtered in linear space). Every level is in ShaderReadOnlyOptimal for
    // every later submission. Returns an invalid handle (and logs an error) when the extent exceeds
    // the device limit or the format cannot be blitted/filtered for a mip chain.
    [[nodiscard]] ImageHandle create_texture_image(const TextureDesc& desc, const void* pixels,
                                                   std::size_t size, VulkanUploadService& uploads);
    // The two steps of create_texture_image: the image without pixels, then its rows
    // (Device::upload_texture_rows, whose errors it throws).
    [[nodiscard]] ImageHandle begin_texture_image(const TextureDesc& desc);
    void upload_texture_rows(ImageHandle image, std::uint32_t first_row, const void* pixels,
                             std::size_t size, VulkanUploadService& uploads);

    // Creates a sampled R16G16B16A16_SFLOAT image (Device::create_sampled_image, ADR-0023
    // section 4): `desc` was validated by the caller with sampled_image_desc_error. With `size`
    // > 0, `data` (mip-major then layer-major, exactly sampled_image_data_bytes(desc) bytes) is
    // uploaded with `uploads` and every level and layer is in ShaderReadOnly for every later
    // submission; with size 0 the image stays in the undefined layout. Returns an
    // invalid handle (and logs an error) when the device cannot create the image for the format,
    // usage, extent or layer count; a Vulkan error throws and leaks nothing.
    [[nodiscard]] ImageHandle create_sampled_image(const SampledImageDesc& desc, const void* data,
                                                   std::size_t size, VulkanUploadService& uploads);

    // One shared sampler (linear filtering, trilinear mips with an unbounded LOD range, repeat
    // addressing, anisotropy when enabled at construction).
    [[nodiscard]] VkSampler sampler() const noexcept {
        return sampler_;
    }

    // The samplers a bind group names (bind_group.hpp, StaticSampler).
    [[nodiscard]] VkSampler static_sampler(StaticSampler sampler) const noexcept {
        switch (sampler) {
        case StaticSampler::LinearRepeat:
            return linear_repeat_sampler_;
        case StaticSampler::ShadowCompare:
            return shadow_compare_sampler_;
        case StaticSampler::LinearClamp:
            break;
        }
        return linear_clamp_sampler_;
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
    [[nodiscard]] VkBufferCreateInfo buffer_create_info(const BufferDesc& desc) const noexcept;
    [[nodiscard]] VkImageCreateInfo image_create_info(const ImageDesc& desc) const noexcept;
    void share_storage_image(VkImageCreateInfo& info) const noexcept;
    [[nodiscard]] MemoryRequirements to_requirements(const VkMemoryRequirements& needs) const;
    // The block of a placement whose resource fits it; throws std::invalid_argument otherwise.
    [[nodiscard]] VmaAllocation placed_allocation(const MemoryRequirements& needs,
                                                  const VulkanPlacement& placement) const;

    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkFormatFeatureFlags uint2_optimal_features_ = 0;
    std::uint32_t max_color_attachments_ = 0;
    std::uint32_t max_image_dimension_2d_ = 0;
    std::uint32_t max_image_dimension_3d_ = 0;
    float max_sampler_anisotropy_ = 0.0F;
    std::size_t storage_buffer_offset_alignment_ = 1;
    VkDeviceSize buffer_image_granularity_ = 1;
    bool multi_draw_indirect_ = false;
    std::array<std::uint32_t, 2> queue_families_{};
    bool shares_queues_ = false;
    bool in_place_uploads_ = false; // supports_in_place_uploads()
    VkDevice device_ = VK_NULL_HANDLE;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkSampler linear_clamp_sampler_ = VK_NULL_HANDLE;
    VkSampler linear_repeat_sampler_ = VK_NULL_HANDLE;
    VkSampler shadow_compare_sampler_ = VK_NULL_HANDLE;

    std::uint64_t next_buffer_id_ = 1;
    std::uint64_t next_image_id_ = 1;
    std::uint64_t next_memory_id_ = 1;
    std::unordered_map<std::uint64_t, VulkanBufferRecord> buffers_;
    std::unordered_map<std::uint64_t, VulkanImageRecord> images_;
    std::unordered_map<std::uint64_t, VmaAllocation> memories_;
};

} // namespace aurore::rhi
