#pragma once

#include <aurore/rhi/descriptor.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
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
// indices. No fancy generation/versioning needed. Bounded (ADR-0021
// section 3): once `capacity` slots are live, allocate() returns
// kInvalidBindlessIndex instead of a slot past the end of the array/buffer
// it indexes (KI-0019).
class BindlessSlotAllocator {
public:
    static constexpr std::uint32_t kUnbounded = std::numeric_limits<std::uint32_t>::max() - 1;

    explicit BindlessSlotAllocator(std::uint32_t capacity = kUnbounded) noexcept
        : capacity_(capacity) {}

    [[nodiscard]] std::uint32_t allocate() {
        if (!free_slots_.empty()) {
            const std::uint32_t slot = free_slots_.back();
            free_slots_.pop_back();
            return slot;
        }
        if (next_slot_ >= capacity_) {
            return kInvalidBindlessIndex;
        }
        return next_slot_++;
    }

    void free(std::uint32_t slot) {
        free_slots_.push_back(slot);
    }

    [[nodiscard]] std::uint32_t allocated_count() const noexcept {
        return next_slot_ - static_cast<std::uint32_t>(free_slots_.size());
    }

    [[nodiscard]] std::uint32_t capacity() const noexcept {
        return capacity_;
    }

    // Slots that can still be handed out: the capacity minus the slots in use.
    [[nodiscard]] std::uint32_t free_count() const noexcept {
        return capacity_ - allocated_count();
    }

private:
    std::uint32_t capacity_;
    std::uint32_t next_slot_ = 0;
    std::vector<std::uint32_t> free_slots_;
};

// The material records written by Device::update_material and not yet on the GPU (0022:T003a,
// ADR-0021 section 4). Vulkan-free and independently unit-testable (test_rhi_types.cpp). The
// storage buffer that holds the records is read by up to kUploadSlotCount frames still executing
// on the GPU, so a CPU write in place can tear a record a shader is reading (M19 found the
// immediate memcpy unsynchronized). queue() keeps a private copy of the record (the caller's
// memory is free at once, the latest write to a slot wins) and the next frame start drains the
// queue into a staging block that a GPU copy, ordered after every earlier frame's reads, moves
// into the buffer.
class PendingMaterialUpdates {
public:
    // A run of consecutive slots, to be copied with one region.
    struct Range {
        std::uint32_t first_slot;
        std::uint32_t slot_count;
    };

    PendingMaterialUpdates(std::uint32_t slot_capacity, std::size_t record_stride)
        : stride_(record_stride), records_(static_cast<std::size_t>(slot_capacity) * record_stride),
          queued_(slot_capacity, false) {}

    // `slot` must be below the capacity and `record` point at `record_stride` readable bytes.
    void queue(std::uint32_t slot, const void* record) {
        std::memcpy(records_.data() + static_cast<std::size_t>(slot) * stride_, record, stride_);
        if (!queued_[slot]) {
            queued_[slot] = true;
            slots_.push_back(slot);
        }
    }

    // Forgets a queued record: the slot was written directly (a freshly created material), so an
    // older queued record of its previous owner must not overwrite it later.
    void discard(std::uint32_t slot) {
        if (queued_[slot]) {
            queued_[slot] = false;
            slots_.erase(std::ranges::find(slots_, slot));
        }
    }

    [[nodiscard]] bool empty() const noexcept {
        return slots_.empty();
    }

    // Copies every queued record into `block` at slot * record_stride (the bytes of every other
    // slot are untouched), fills `ranges` with the runs of consecutive queued slots in ascending
    // order and empties the queue.
    void drain_into(std::byte* block, std::vector<Range>& ranges) {
        ranges.clear();
        std::ranges::sort(slots_);
        for (const std::uint32_t slot : slots_) {
            const std::size_t offset = static_cast<std::size_t>(slot) * stride_;
            std::memcpy(block + offset, records_.data() + offset, stride_);
            queued_[slot] = false;
            if (!ranges.empty() && ranges.back().first_slot + ranges.back().slot_count == slot) {
                ++ranges.back().slot_count;
            } else {
                ranges.push_back({.first_slot = slot, .slot_count = 1});
            }
        }
        slots_.clear();
    }

private:
    std::size_t stride_;
    std::vector<std::byte> records_;
    std::vector<bool> queued_;
    std::vector<std::uint32_t> slots_;
};

// Which images the caller asked to be the device-global environment's cube and BRDF lookup, and
// whether the two descriptors still have to be rewritten (0024:T001, ADR-0023 section 4).
// Vulkan-free and independently unit-testable (test_sampled_image.cpp). The descriptors are
// rewritten only at a frame start after every frame in flight has finished (a rewrite while a
// pending frame reads them is a data race, unlike the buffer uploads, which a GPU copy orders), so
// the request is only recorded here and applied later. A null handle selects the binding's
// placeholder; the latest request wins; destroying a requested image falls back to the placeholder.
class EnvironmentBindingState {
public:
    // Requests the pair. A request that repeats the current pair does not dirty an applied state:
    // a caller that binds every frame (like update_lights) must not drain the GPU each time, and
    // on_destroy already clears a stored handle that stops being live.
    void request(ImageHandle cube, ImageHandle brdf_lookup) noexcept {
        if (cube == cube_ && brdf_lookup == brdf_lookup_) {
            return;
        }
        cube_ = cube;
        brdf_lookup_ = brdf_lookup;
        dirty_ = true;
    }

    // An image is being destroyed: when it is a requested one the binding falls back to its
    // placeholder and the descriptors become dirty. Returns whether a requested image was hit.
    bool on_destroy(ImageHandle image) noexcept {
        bool hit = false;
        if (image.valid() && image == cube_) {
            cube_ = ImageHandle{};
            hit = true;
        }
        if (image.valid() && image == brdf_lookup_) {
            brdf_lookup_ = ImageHandle{};
            hit = true;
        }
        dirty_ = dirty_ || hit;
        return hit;
    }

    [[nodiscard]] bool dirty() const noexcept {
        return dirty_;
    }
    // The requested images (null = the placeholder). Valid to read at any time.
    [[nodiscard]] ImageHandle cube() const noexcept {
        return cube_;
    }
    [[nodiscard]] ImageHandle brdf_lookup() const noexcept {
        return brdf_lookup_;
    }
    // The descriptors now match the request.
    void mark_applied() noexcept {
        dirty_ = false;
    }

private:
    ImageHandle cube_{};
    ImageHandle brdf_lookup_{};
    bool dirty_ = false;
};

// The atmosphere twin of EnvironmentBindingState (ADR-0033 section 2, 0035:T001): which images the
// caller asked to be the four device-global atmosphere lookups (transmittance, multiple
// scattering, sky view, aerial perspective, in that order) and whether the descriptors still have
// to be rewritten. Same rules: a null handle selects the placeholder, the latest request wins, a
// repeated request does not dirty an applied state, destroying a requested image falls back to its
// placeholder. Vulkan-free and unit-testable (test_rhi_volumes.cpp).
class AtmosphereBindingState {
public:
    static constexpr std::size_t kCount = 4;

    void request(const AtmosphereImages& images) noexcept {
        const std::array<ImageHandle, kCount> requested{images.transmittance,
                                                        images.multi_scattering, images.sky_view,
                                                        images.aerial_perspective};
        if (requested == images_) {
            return;
        }
        images_ = requested;
        dirty_ = true;
    }

    bool on_destroy(ImageHandle image) noexcept {
        bool hit = false;
        for (ImageHandle& slot : images_) {
            if (image.valid() && slot == image) {
                slot = ImageHandle{};
                hit = true;
            }
        }
        dirty_ = dirty_ || hit;
        return hit;
    }

    [[nodiscard]] bool dirty() const noexcept {
        return dirty_;
    }
    // The requested images in binding order (null = the placeholder).
    [[nodiscard]] const std::array<ImageHandle, kCount>& images() const noexcept {
        return images_;
    }
    void mark_applied() noexcept {
        dirty_ = false;
    }

private:
    std::array<ImageHandle, kCount> images_{};
    bool dirty_ = false;
};

// The fog twin of AtmosphereBindingState (ADR-0034 section 6, 0036:T002): the one image the caller
// asked to be the integrated fog volume (binding 15), with the same rules. Vulkan-free and
// unit-testable (test_rhi_volumes.cpp).
class FogBindingState {
public:
    void request(ImageHandle volume) noexcept {
        if (volume == volume_) {
            return;
        }
        volume_ = volume;
        dirty_ = true;
    }

    bool on_destroy(ImageHandle image) noexcept {
        const bool hit = image.valid() && image == volume_;
        if (hit) {
            volume_ = ImageHandle{};
        }
        dirty_ = dirty_ || hit;
        return hit;
    }

    [[nodiscard]] bool dirty() const noexcept {
        return dirty_;
    }
    // The requested volume (null = the placeholder).
    [[nodiscard]] ImageHandle volume() const noexcept {
        return volume_;
    }
    void mark_applied() noexcept {
        dirty_ = false;
    }

private:
    ImageHandle volume_{};
    bool dirty_ = false;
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
    static constexpr VkDeviceSize kMaterialParamsStride = 64;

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
    [[nodiscard]] std::uint32_t free_slot_count() const noexcept {
        return slots_.free_count();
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
    [[nodiscard]] std::uint32_t free_material_slot_count() const noexcept {
        return material_slots_.free_count();
    }

    // Writes `size` bytes (must equal kMaterialParamsStride) into the
    // material parameter buffer at `slot`'s offset - a plain memcpy into
    // the persistently-mapped buffer, no Vulkan call needed (spec 0006
    // T005/T006). Only for a freshly allocated slot (Device::create_material): no frame in
    // flight reads it yet, because a slot returns through the deferred deletion queue.
    void write_material(std::uint32_t slot, const void* data, std::size_t size) const;

    // Queues `size` bytes (must equal kMaterialParamsStride) as the new record of a live
    // material slot (Device::update_material). The GPU buffer changes only in
    // record_pending_uploads() at the next frame start (0022:T003a, ADR-0021 section 4), never
    // under a frame that is still reading it; the latest call before a frame wins.
    void queue_material_update(std::uint32_t slot, const void* data, std::size_t size);

    // Drops a record queued for `slot` (Device::destroy_material). The slot is freed only after
    // the deferred deletion wait, which covers commands recorded before the destroy call; a copy
    // recorded afterwards would land on the slot's next owner, so nothing may stay queued.
    void discard_material_update(std::uint32_t slot) {
        pending_materials_.discard(slot);
    }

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

    // Queues the environment parameter record (Device::update_environment, ADR-0023 section 4):
    // `size` must equal kEnvironmentParamsSize. Shaped and timed exactly like write_lights(): the
    // GPU buffer changes only in record_pending_uploads(), the latest call before a frame wins.
    void write_environment_params(const void* data, std::size_t size);
    // Re-copies the whole pending environment record at the next frame start (0035:T002b): an
    // unbound diffuse source gives the record its CPU coefficients back.
    void mark_environment_dirty() noexcept {
        environment_dirty_ = true;
    }

    // Queues the atmosphere parameter record (Device::update_atmosphere, 0035:T001a): `size` must
    // equal kAtmosphereParamsSize. Shaped and timed exactly like write_environment_params().
    void write_atmosphere_params(const void* data, std::size_t size);

    // Queues the fog parameter record (Device::update_fog, 0036:T002): `size` must equal
    // kFogParamsSize. Shaped and timed exactly like write_atmosphere_params().
    void write_fog_params(const void* data, std::size_t size);

    // Queues the terrain layer record (Device::update_terrain, 0037:T002a): `size` must equal
    // kTerrainParamsSize. Shaped and timed exactly like write_fog_params().
    void write_terrain_params(const void* data, std::size_t size);

    // Queues the vegetation record (Device::update_vegetation, 0038:T003): `size` must equal
    // kVegetationParamsSize. Shaped and timed exactly like write_terrain_params().
    void write_vegetation_params(const void* data, std::size_t size);

    // Writes the combined image/sampler descriptors of the environment cube and BRDF lookup
    // (bindings 7 and 8) with `sampler` (the device's clamp-to-edge environment sampler); the
    // views must be a cube view and a 2D view of sampled images in the shader-read layout. Not
    // frame-safe by itself: the caller calls it at init or at a frame start after waiting every
    // frame in flight (see EnvironmentBindingState).
    void write_environment_images(VkImageView cube_view, VkImageView brdf_lookup_view,
                                  VkSampler sampler) const;

    // Writes the four atmosphere combined image/sampler descriptors (bindings 10 to 13, 0035:T001)
    // with `sampler` (the environment's clamp-to-edge sampler): three 2D views and one 3D view, in
    // AtmosphereBindingState order, of sampled images in the shader-read layout. Not frame-safe by
    // itself, exactly like write_environment_images.
    void write_atmosphere_images(const std::array<VkImageView, 4>& views, VkSampler sampler) const;

    // Writes the fog volume's combined image/sampler descriptor (binding 15, 0036:T002): a 3D view
    // of a sampled image in the shader-read layout. Not frame-safe by itself, exactly like
    // write_environment_images.
    void write_fog_volume(VkImageView view, VkSampler sampler) const;

    // Records the pending light/cascade uploads (if any) into `cmd`, which
    // must be in the recording state with `frame_slot`'s in-flight fence
    // already waited. A non-null `diffuse_source` (Device::bind_environment_diffuse, 0035:T002b)
    // is copied, kEnvironmentDiffuseShSize bytes at `diffuse_offset`, over the start of the
    // environment record every call, inside the same barriers; a queued CPU record then only
    // supplies its remaining bytes. No-op when nothing is pending and no source is given.
    void record_pending_uploads(VkCommandBuffer cmd, std::uint32_t frame_slot,
                                VkBuffer diffuse_source, VkDeviceSize diffuse_offset);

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

    // The EnvironmentParams record (0024:T001, binding kEnvironmentParamsDescriptorBinding): one
    // kEnvironmentParamsSize record, zero at creation (`has_environment` = 0), updated only by
    // record_pending_uploads() like the light buffer.
    VkBuffer environment_params_buffer_ = VK_NULL_HANDLE;
    VmaAllocation environment_params_allocation_ = VK_NULL_HANDLE;

    // The AtmosphereParams record (0035:T001a, binding kAtmosphereParamsDescriptorBinding): one
    // kAtmosphereParamsSize record, zero at creation (flags = 0, no atmosphere), updated only by
    // record_pending_uploads() like the environment record.
    VkBuffer atmosphere_params_buffer_ = VK_NULL_HANDLE;
    VmaAllocation atmosphere_params_allocation_ = VK_NULL_HANDLE;

    // The FogParams record (0036:T002, binding kFogParamsDescriptorBinding), like the atmosphere's.
    VkBuffer fog_params_buffer_ = VK_NULL_HANDLE;
    VmaAllocation fog_params_allocation_ = VK_NULL_HANDLE;

    // The TerrainParams record (0037:T002a, binding kTerrainParamsDescriptorBinding), like the
    // fog's.
    VkBuffer terrain_params_buffer_ = VK_NULL_HANDLE;
    VmaAllocation terrain_params_allocation_ = VK_NULL_HANDLE;

    // The VegetationParams record (0038:T003, binding kVegetationParamsDescriptorBinding), like the
    // terrain's.
    VkBuffer vegetation_params_buffer_ = VK_NULL_HANDLE;
    VmaAllocation vegetation_params_allocation_ = VK_NULL_HANDLE;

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
    PendingMaterialUpdates pending_materials_{kMaxMaterials,
                                              static_cast<std::size_t>(kMaterialParamsStride)};
    std::vector<PendingMaterialUpdates::Range> material_ranges_; // scratch of the drain
    std::vector<VkBufferCopy> material_copies_;                  // scratch of the copy regions
    std::vector<std::byte> pending_shadow_cascades_;
    std::vector<std::byte> pending_environment_;
    bool environment_dirty_ = false;
    std::vector<std::byte> pending_atmosphere_;
    bool atmosphere_dirty_ = false;
    std::vector<std::byte> pending_fog_;
    bool fog_dirty_ = false;
    std::vector<std::byte> pending_terrain_;
    bool terrain_dirty_ = false;
    std::vector<std::byte> pending_vegetation_;
    bool vegetation_dirty_ = false;
    std::size_t pending_light_bytes_ = 0;
    std::size_t pending_cascade_bytes_ = 0;
    bool lights_dirty_ = false;
    bool cascades_dirty_ = false;
    struct UploadStaging {
        VkBuffer buffer = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        void* mapped = nullptr;
    };
    // One buffer per frame slot: [lights block | shadow cascade block | material records block |
    // environment record | atmosphere record | fog record]; the material block is indexed like the
    // material buffer (slot * kMaterialParamsStride).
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

    BindlessSlotAllocator slots_{kMaxTextures};
    BindlessSlotAllocator material_slots_{kMaxMaterials};
};

} // namespace aurore::rhi
