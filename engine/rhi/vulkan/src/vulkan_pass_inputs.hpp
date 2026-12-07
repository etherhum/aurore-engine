#pragma once

#include <aurore/rhi/descriptor.hpp>

#include <array>
#include <cstdint>

#include "vulkan_frame_context.hpp"
#include "vulkan_resources.hpp"

namespace aurore::rhi {

// pass_inputs_error against the live images of `resources`: only an image made by create_image
// (no per-mip views, depth 1) is describable.
[[nodiscard]] const char* validate_pass_inputs(const PassInputs& inputs,
                                               const VulkanResourceManager& resources);

// The backend of CommandList::bind_pass_inputs (ADR-0034 section 6, 0036:T001): the descriptor set
// layout of set kPassInputDescriptorSet, which every graphics pipeline layout carries, and one
// descriptor pool per frame in flight. A set is allocated fresh, written once with the images'
// own whole views and never updated, so it needs no flags beyond PARTIALLY_BOUND (the depth slot
// may stay unwritten). Not thread-safe: the render thread records frames.
class VulkanPassInputs {
public:
    explicit VulkanPassInputs(VkDevice device);
    ~VulkanPassInputs();

    VulkanPassInputs(const VulkanPassInputs&) = delete;
    VulkanPassInputs& operator=(const VulkanPassInputs&) = delete;
    VulkanPassInputs(VulkanPassInputs&&) = delete;
    VulkanPassInputs& operator=(VulkanPassInputs&&) = delete;

    // The layout every graphics pipeline layout carries at set kPassInputDescriptorSet.
    [[nodiscard]] VkDescriptorSetLayout layout() const noexcept {
        return layout_;
    }

    // Frame slot `slot` begins (its in-flight fence was waited): its previous sets are released.
    void begin_frame(std::uint32_t slot);

    // Allocates a set from frame slot `slot`'s pool, writes `inputs` (already validated) into it
    // and binds it at set kPassInputDescriptorSet of `layout` on `cmd`. Throws std::runtime_error
    // when the slot already holds kMaxPassInputBindsPerFrame sets; nothing is recorded then.
    void bind_in_frame(VkCommandBuffer cmd, VkPipelineLayout layout, std::uint32_t slot,
                       const PassInputs& inputs, const VulkanResourceManager& resources);

private:
    struct FrameSets {
        VkDescriptorPool pool = VK_NULL_HANDLE;
        std::uint32_t used = 0;
    };

    void destroy() noexcept;

    VkDevice device_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
    // Nearest, clamp-to-edge: D32_SFLOAT need not support linear filtering, and a full-screen pass
    // reads its inputs texel for texel.
    VkSampler sampler_ = VK_NULL_HANDLE;
    std::array<FrameSets, VulkanFrameContext::kMaxFramesInFlight> frames_{};
};

} // namespace aurore::rhi
