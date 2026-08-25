#pragma once

#include "vulkan_common.hpp"

#include <vk_mem_alloc.h>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/types.hpp>

#include <cstdint>
#include <unordered_map>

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

    void upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                            std::size_t size, VkQueue queue, uint32_t queue_family_index);

    [[nodiscard]] VkBuffer get_buffer(BufferHandle handle) const;
    [[nodiscard]] VkImage get_image(ImageHandle handle) const;
    [[nodiscard]] VkImageView get_image_view(ImageHandle handle) const;

    [[nodiscard]] VmaAllocator allocator() const noexcept { return allocator_; }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VmaAllocator allocator_ = VK_NULL_HANDLE;

    std::uint64_t next_buffer_id_ = 1;
    std::uint64_t next_image_id_ = 1;
    std::unordered_map<std::uint64_t, VulkanBufferRecord> buffers_;
    std::unordered_map<std::uint64_t, VulkanImageRecord> images_;
};

} // namespace aurore::rhi
