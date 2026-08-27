#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "vulkan_common.hpp"

// Forward declarations only (not <vk_mem_alloc.h>) so this
// Vulkan-backend-private header stays includable from
// tests/test_rhi_types.cpp without requiring VMA's include path there
// (aurore_rhi links VulkanMemoryAllocator PRIVATE, per
// engine/rhi/CMakeLists.txt) - mirrors the pointer typedefs
// vk_mem_alloc.h itself defines.
struct VmaAllocator_T;
using VmaAllocator = VmaAllocator_T*;
struct VmaAllocation_T;
using VmaAllocation = VmaAllocation_T*;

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

    void free(std::uint32_t slot) {
        free_slots_.push_back(slot);
    }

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
//
// Extended by spec 0006 (Materials, T005) with a second binding: a
// single, fixed-capacity VK_DESCRIPTOR_TYPE_STORAGE_BUFFER holding an
// array of material parameter structs, persistently mapped so the CPU
// can write a material's parameters with a plain memcpy (no
// vkUpdateDescriptorSets per material edit — only the one descriptor
// write at creation, pointing at the whole buffer). This class is
// intentionally Vulkan-backend-private and knows nothing about
// `aurore::materials::MaterialParams` (which lives in a higher-level
// module that depends on `aurore_rhi`, not the reverse, per ADR-0003) —
// it only knows the element stride in bytes (kMaterialParamsStride),
// which must match `sizeof(aurore::materials::MaterialParams)` exactly
// (verified by a cross-module static_assert-style comment, not a
// compile-time check across modules — see plan.md).
class VulkanBindlessDescriptors {
public:
    // Generous fixed upper bound on live textures; cheap to allocate,
    // avoids near-term reallocation as texture count grows in later
    // phases (plan.md).
    static constexpr std::uint32_t kMaxTextures = 1024;

    // Generous fixed upper bound on live materials (spec 0006 plan.md —
    // mirrors kMaxTextures's "fixed generous upper bound" precedent).
    static constexpr std::uint32_t kMaxMaterials = 256;

    // Must match sizeof(aurore::materials::MaterialParams) exactly
    // (engine/materials/include/aurore/materials/material_params.hpp).
    static constexpr VkDeviceSize kMaterialParamsStride = 32;

    // Must match sizeof(aurore::materials::LightParams) exactly
    // (engine/materials/include/aurore/materials/light_params.hpp,
    // spec 0007 T005).
    static constexpr VkDeviceSize kLightParamsSize = 48;

    explicit VulkanBindlessDescriptors(VkDevice device, VmaAllocator allocator);
    ~VulkanBindlessDescriptors();

    VulkanBindlessDescriptors(const VulkanBindlessDescriptors&) = delete;
    VulkanBindlessDescriptors& operator=(const VulkanBindlessDescriptors&) = delete;
    VulkanBindlessDescriptors(VulkanBindlessDescriptors&&) = delete;
    VulkanBindlessDescriptors& operator=(VulkanBindlessDescriptors&&) = delete;

    // Allocates the next free slot index.
    [[nodiscard]] std::uint32_t allocate_slot() {
        return slots_.allocate();
    }
    void free_slot(std::uint32_t slot) {
        slots_.free(slot);
    }

    // Writes a combined image sampler descriptor into the given slot.
    void write_texture(std::uint32_t slot, VkImageView view, VkSampler sampler) const;

    // Material parameter buffer slot allocation (spec 0006 T005/T006) -
    // reuses this same BindlessSlotAllocator class (a second, separate
    // instance: material_slots_ below), mirroring the texture slot
    // pattern exactly. Kept here rather than delegated to
    // engine/materials so that Device::destroy_material (VulkanDevice)
    // can defer the free through the same DeferredDeletionQueue
    // instance it already owns, the same way destroy_texture does -
    // engine/materials has no access to that Vulkan-backend-private
    // queue (see plan.md's lifecycle discussion).
    [[nodiscard]] std::uint32_t allocate_material_slot() {
        return material_slots_.allocate();
    }
    void free_material_slot(std::uint32_t slot) {
        material_slots_.free(slot);
    }

    // Writes `size` bytes (must equal kMaterialParamsStride) into the
    // material parameter buffer at `slot`'s offset — a plain memcpy into
    // the persistently-mapped buffer, no Vulkan call needed (spec 0006
    // T005/T006). The caller (engine/materials) is responsible for not
    // writing to a slot that a still-in-flight command buffer may be
    // reading with a stale material_index (see spec 0006 plan.md's
    // deferred-deletion discussion) — this method has no knowledge of
    // frame lifetimes.
    void write_material(std::uint32_t slot, const void* data, std::size_t size) const;

    // Writes `size` bytes (must equal kLightParamsSize) into the
    // single-instance light uniform buffer - a plain memcpy into the
    // persistently-mapped buffer (spec 0007 T005). There is exactly one
    // instance (no per-object/per-material slot to select), unlike
    // write_material - the whole buffer is always "the" scene light.
    void write_light(const void* data, std::size_t size) const;

    [[nodiscard]] VkDescriptorSetLayout layout() const noexcept {
        return layout_;
    }
    [[nodiscard]] VkDescriptorSet set() const noexcept {
        return set_;
    }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;

    VkBuffer material_buffer_ = VK_NULL_HANDLE;
    VmaAllocation material_allocation_ = VK_NULL_HANDLE;
    void* material_buffer_mapped_ = nullptr;

    VkBuffer light_buffer_ = VK_NULL_HANDLE;
    VmaAllocation light_allocation_ = VK_NULL_HANDLE;
    void* light_buffer_mapped_ = nullptr;

    BindlessSlotAllocator slots_;
    BindlessSlotAllocator material_slots_;
};

} // namespace aurore::rhi
