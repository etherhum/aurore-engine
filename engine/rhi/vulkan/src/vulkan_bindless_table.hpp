#pragma once

#include <aurore/rhi/bindless_members.hpp>

#include <cstdint>

#include "vulkan_common.hpp"

namespace aurore::rhi {

// The bindless table of ADR-0043 Decision 2: one descriptor set holding the shared sampler and an
// array of separate 2D textures (shaders/bindless.slang) with a variable count, which knows its
// members. Pipelines whose shaders read it get it bound by bind_pipeline. Adding a texture writes
// an unused slot, which is allowed while frames are executing (update after bind, partially bound).
class VulkanBindlessTable {
public:
    // The most textures the table holds. The device's own limit (`device_limit`,
    // DeviceCapabilities::max_bindless_textures) can lower it; desktop limits are far above.
    static constexpr std::uint32_t kMaxTextures = 16384;

    VulkanBindlessTable(VkDevice device, VkSampler sampler, std::uint32_t device_limit);
    ~VulkanBindlessTable();

    VulkanBindlessTable(const VulkanBindlessTable&) = delete;
    VulkanBindlessTable& operator=(const VulkanBindlessTable&) = delete;
    VulkanBindlessTable(VulkanBindlessTable&&) = delete;
    VulkanBindlessTable& operator=(VulkanBindlessTable&&) = delete;

    // Makes `image` a member through `view` (a 2D view in the shader-read layout when sampled).
    // Returns its slot, or kInvalidBindlessIndex when the table is full.
    [[nodiscard]] std::uint32_t add(ImageHandle image, VkImageView view);
    // Empties a slot no frame in flight reads any more.
    void remove(std::uint32_t slot) {
        members_.remove(slot);
    }

    [[nodiscard]] const BindlessMembers& members() const noexcept {
        return members_;
    }
    [[nodiscard]] VkDescriptorSetLayout layout() const noexcept {
        return layout_;
    }
    [[nodiscard]] VkDescriptorSet set() const noexcept {
        return set_;
    }

private:
    void destroy() noexcept;

    VkDevice device_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    BindlessMembers members_;
};

} // namespace aurore::rhi
