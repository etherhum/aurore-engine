#pragma once

#include "vulkan_common.hpp"

#include <cstdint>
#include <vector>

namespace aurore::rhi {

// Simple free-list-on-top-of-a-counter slot allocator, Vulkan-free and
// independently unit-testable (see test_rhi_types.cpp) — used by
// VulkanBindlessDescriptors to hand out bindless descriptor array
// indices. No fancy generation/versioning needed: M3 only ever
// registers one texture, but the allocator must stay correct as more
// textures are added in later phases.
class BindlessSlotAllocator {
public:
    [[nodiscard]] std::uint32_t allocate() {
        if (!free_slots_.empty()) {
            const std::uint32_t slot = free_slots_.back();
            free_slots_.pop_back();
            return slot;
        }
        return next_slot_++;
    }

    void free(std::uint32_t slot) { free_slots_.push_back(slot); }

    [[nodiscard]] std::uint32_t allocated_count() const noexcept {
        return next_slot_ - static_cast<std::uint32_t>(free_slots_.size());
    }

private:
    std::uint32_t next_slot_ = 0;
    std::vector<std::uint32_t> free_slots_;
};

// Global bindless descriptor set (spec 0003 Q2: classic Descriptor
// Indexing, not VK_EXT_descriptor_heap). A single VkDescriptorSetLayout
// with one binding (VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
// VARIABLE_DESCRIPTOR_COUNT + PARTIALLY_BOUND + UPDATE_AFTER_BIND),
// allocated once at device-init time — not duplicated per frame in
// flight, since UPDATE_AFTER_BIND allows safe writes at the per-frame
// "safe point" pattern (after that frame's in-flight fence wait, before
// recording its commands), per plan.md.
class VulkanBindlessDescriptors {
public:
    // Generous fixed upper bound on live textures; cheap to allocate,
    // avoids near-term reallocation as texture count grows in later
    // phases (plan.md).
    static constexpr std::uint32_t kMaxTextures = 1024;

    explicit VulkanBindlessDescriptors(VkDevice device);
    ~VulkanBindlessDescriptors();

    VulkanBindlessDescriptors(const VulkanBindlessDescriptors&) = delete;
    VulkanBindlessDescriptors& operator=(const VulkanBindlessDescriptors&) = delete;
    VulkanBindlessDescriptors(VulkanBindlessDescriptors&&) = delete;
    VulkanBindlessDescriptors& operator=(VulkanBindlessDescriptors&&) = delete;

    // Allocates the next free slot index.
    [[nodiscard]] std::uint32_t allocate_slot() { return slots_.allocate(); }
    void free_slot(std::uint32_t slot) { slots_.free(slot); }

    // Writes a combined image sampler descriptor into the given slot.
    void write_texture(std::uint32_t slot, VkImageView view, VkSampler sampler) const;

    [[nodiscard]] VkDescriptorSetLayout layout() const noexcept { return layout_; }
    [[nodiscard]] VkDescriptorSet set() const noexcept { return set_; }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;

    BindlessSlotAllocator slots_;
};

} // namespace aurore::rhi
