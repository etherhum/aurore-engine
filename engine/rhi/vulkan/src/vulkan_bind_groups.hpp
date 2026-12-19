#pragma once

#include <aurore/rhi/bind_group.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "vulkan_common.hpp"
#include "vulkan_frame_context.hpp"
#include "vulkan_resources.hpp"

namespace aurore::rhi {

// The descriptor set layout of one parameter block, visible to `stages`. The caller owns it.
[[nodiscard]] VkDescriptorSetLayout
create_bind_group_layout(VkDevice device, const BindGroupLayout& layout, VkShaderStageFlags stages);

// bind_group_error against the live images and buffers of `manager`.
[[nodiscard]] std::string validate_bind_group(const BindGroupLayout& layout,
                                              std::span<const BindGroupResource> resources,
                                              const VulkanResourceManager& manager);

// The descriptor sets behind CommandList::bind_group. A set is allocated for the call, written once
// before it is bound and never updated afterwards, so it needs no update-after-bind feature. It
// belongs to an arena: one per frame slot, recycled when the slot begins again (its in-flight fence
// was waited), and one for the blocking compute job, recycled when the job ends. An arena grows by
// whole descriptor pools and keeps them. Render thread only.
class VulkanBindGroups {
public:
    // The arena of the running compute job; the frame slots come first.
    static constexpr std::size_t kJobArena = VulkanFrameContext::kMaxFramesInFlight;

    explicit VulkanBindGroups(VkDevice device) : device_(device) {}
    ~VulkanBindGroups();

    VulkanBindGroups(const VulkanBindGroups&) = delete;
    VulkanBindGroups& operator=(const VulkanBindGroups&) = delete;
    VulkanBindGroups(VulkanBindGroups&&) = delete;
    VulkanBindGroups& operator=(VulkanBindGroups&&) = delete;

    // Releases every set and transient view of `arena`, which the GPU must have finished with.
    void recycle(std::size_t arena);

    // A set of `set_layout` (create_bind_group_layout of `layout`) holding `resources`, which the
    // caller validated.
    [[nodiscard]] VkDescriptorSet write(std::size_t arena, const BindGroupLayout& layout,
                                        VkDescriptorSetLayout set_layout,
                                        std::span<const BindGroupResource> resources,
                                        const VulkanResourceManager& manager);

private:
    struct Arena {
        std::vector<VkDescriptorPool> pools;
        std::size_t current = 0; // the pool sets are taken from; the earlier ones are full
        std::vector<VkImageView> views;
    };

    [[nodiscard]] VkDescriptorSet allocate(Arena& arena, VkDescriptorSetLayout set_layout);
    [[nodiscard]] VkImageView sampled_view(Arena& arena, const SampledTextureView& view,
                                           TextureShape shape,
                                           const VulkanResourceManager& manager);
    [[nodiscard]] VkImageView storage_view(Arena& arena, const StorageTextureView& view,
                                           TextureShape shape,
                                           const VulkanResourceManager& manager);
    [[nodiscard]] VkImageView create_view(Arena& arena, const VulkanImageRecord& record,
                                          VkImageViewType type, std::uint32_t base_mip,
                                          std::uint32_t mip_count);

    VkDevice device_ = VK_NULL_HANDLE;
    std::array<Arena, kJobArena + 1> arenas_{};
};

} // namespace aurore::rhi
