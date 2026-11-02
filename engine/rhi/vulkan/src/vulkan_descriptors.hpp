#pragma once

#include <array>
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

    // Must match sizeof(aurore::lighting::LightData) exactly
    // (engine/lighting/include/aurore/lighting/light_data.hpp, spec
    // 0008 T007 - replaces M7's single-instance LightParams UBO at
    // this same binding).
    static constexpr VkDeviceSize kLightDataStride = 48;

    // Mirrors aurore::lighting::cluster_config.hpp's kMaxLights exactly
    // (engine/rhi cannot depend on engine/lighting, per ADR-0003
    // layering - this is a duplicated, cross-checked constant, same
    // pattern already used for kMaterialParamsStride).
    static constexpr std::uint32_t kMaxLights = 64;

    // Mirrors aurore::lighting::cluster_config.hpp's kClusterCount
    // (16 * 9 * 24) and ClusterLightRange's 8-byte size exactly.
    static constexpr std::uint32_t kClusterCount = 16 * 9 * 24;
    static constexpr VkDeviceSize kClusterLightRangeStride = 8;

    // Mirrors aurore::lighting::cluster_config.hpp's
    // kLightIndexListCapacity (kClusterCount * kMaxLightsPerCluster=32)
    // exactly; entries are plain uint32 light indices.
    static constexpr std::uint32_t kLightIndexListCapacity = kClusterCount * 32;
    static constexpr VkDeviceSize kLightIndexStride = 4;

    // Mirrors aurore::shadows::kCascadeCount /
    // aurore::shadows::kShadowMapResolution exactly (engine/rhi cannot
    // depend on engine/shadows, per ADR-0003 layering - same
    // duplicated-and-cross-checked-constant pattern already used for
    // kMaxLights above). Public so vulkan_device.cpp can size the real
    // shadow map image array it creates at device-init time (spec 0009
    // T009) with the same constants this class uses to size the
    // ShadowCascadeData storage buffer below.
    static constexpr std::uint32_t kCascadeCount = 4;
    static constexpr std::uint32_t kShadowMapResolution = 2048;

    // Must match sizeof(aurore::shadows::ShadowCascadeData) exactly
    // (engine/shadows/include/aurore/shadows/cascade_data.hpp).
    static constexpr VkDeviceSize kShadowCascadeDataStride = 80;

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

    // Queues `light_count` (must be <= kMaxLights) LightData-sized entries
    // for the light data storage buffer, starting at offset 0 (spec 0008
    // T007 - replaces M7's single-instance write_light()). Lights are
    // uploaded as one dense array each time (no per-light slot allocator -
    // spec 0008 plan.md's "Light population": the *set* of active lights
    // doesn't grow/shrink at runtime in this milestone). The GPU buffer is
    // updated by the next record_pending_uploads(), never by the CPU
    // directly (see "Frame-in-flight safe uploads" below); the latest call
    // before a frame wins.
    void write_lights(const void* data, std::uint32_t light_count);

    // Queues `cascade_count` (must be <= kCascadeCount)
    // ShadowCascadeData-sized entries for the shadow cascade storage
    // buffer, starting at offset 0 (spec 0009 T009), mirroring
    // write_lights()'s shape and timing exactly. Recomputed and re-uploaded
    // once per frame by the caller (the camera moves every frame - no
    // caching, spec.md's non-goals).
    void write_shadow_cascades(const void* data, std::uint32_t cascade_count);

    // Records the pending light/cascade uploads (if any) into `cmd`, which
    // must be in the recording state with `frame_slot`'s in-flight fence
    // already waited. No-op when nothing is pending.
    void record_pending_uploads(VkCommandBuffer cmd, std::uint32_t frame_slot);

    // Writes the shadow map depth image array's combined image/sampler
    // descriptor (spec 0009 T007) - `view` must be the image's "whole
    // array" view (VK_IMAGE_VIEW_TYPE_2D_ARRAY, all layers, per T006's
    // VulkanResourceManager::get_image_view), sampled with this class's
    // own dedicated comparison sampler (shadow_sampler()), not the
    // bindless array's default linear/repeat sampler. Called once by
    // VulkanDevice::bind_shadow_map_array() once the real shadow map
    // image array exists (spec 0009 T009) - binding
    // kShadowMapArrayDescriptorBinding is PARTIALLY_BOUND, so leaving it
    // unwritten until then is valid.
    void write_shadow_map_array(VkImageView view) const;

    [[nodiscard]] VkSampler shadow_sampler() const noexcept {
        return shadow_sampler_;
    }

    [[nodiscard]] VkDescriptorSetLayout layout() const noexcept {
        return layout_;
    }
    [[nodiscard]] VkDescriptorSet set() const noexcept {
        return set_;
    }

    // Staging slots for record_pending_uploads(); must cover VulkanFrameContext::kMaxFramesInFlight
    // (asserted in vulkan_device.cpp).
    static constexpr std::uint32_t kUploadSlotCount = 2;

private:
    void create_upload_staging();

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

    // Per-cascade shadow view-projection storage buffer (spec 0009
    // T009) - same shape and upload path as light_buffer_ (updated only by
    // record_pending_uploads()).
    VkBuffer shadow_cascade_buffer_ = VK_NULL_HANDLE;
    VmaAllocation shadow_cascade_allocation_ = VK_NULL_HANDLE;
    void* shadow_cascade_buffer_mapped_ = nullptr;

    // Frame-in-flight safe uploads (0021:T001a). The two storage buffers
    // above are read by up to kUploadSlotCount frames still executing on
    // the GPU, so the CPU never writes them: write_lights() /
    // write_shadow_cascades() copy into these pending blocks, and
    // record_pending_uploads() records, at the start of the frame's command
    // buffer, a barrier (earlier frames' shader reads -> transfer write),
    // a vkCmdCopyBuffer from this frame slot's staging buffer and a barrier
    // (transfer write -> shader read). The slot's staging buffer is safe to
    // write because render_frame() has waited the slot's in-flight fence.
    std::vector<std::byte> pending_lights_;
    std::vector<std::byte> pending_shadow_cascades_;
    std::size_t pending_light_bytes_ = 0;
    std::size_t pending_cascade_bytes_ = 0;
    bool lights_dirty_ = false;
    bool cascades_dirty_ = false;
    struct UploadStaging {
        VkBuffer buffer = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        void* mapped = nullptr;
    };
    // One buffer per frame slot: [lights block | shadow cascade block].
    std::array<UploadStaging, kUploadSlotCount> upload_staging_{};

    // GPU-internal only (spec 0008 T007) - written by the light-culling
    // compute pass, read by the fragment shader; never CPU-writable, no
    // mapped pointer kept.
    VkBuffer cluster_range_buffer_ = VK_NULL_HANDLE;
    VmaAllocation cluster_range_allocation_ = VK_NULL_HANDLE;
    VkBuffer light_index_list_buffer_ = VK_NULL_HANDLE;
    VmaAllocation light_index_list_allocation_ = VK_NULL_HANDLE;

    // Dedicated hardware-PCF comparison sampler for the shadow map array
    // (spec 0009 T007) - VK_COMPARE_OP_LESS + CLAMP_TO_BORDER with a
    // max-depth (1.0) border color, so samples outside the shadow map's
    // frustum read as "not in shadow" (fully lit), per research.md.
    // Distinct from VulkanResourceManager's shared bindless-texture
    // sampler (linear/repeat, no comparison) - never used interchangeably.
    VkSampler shadow_sampler_ = VK_NULL_HANDLE;

    BindlessSlotAllocator slots_;
    BindlessSlotAllocator material_slots_;
};

} // namespace aurore::rhi
