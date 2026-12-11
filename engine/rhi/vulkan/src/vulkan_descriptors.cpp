#include "vulkan_descriptors.hpp"

#include <aurore/rhi/descriptor.hpp>

#include <array>
#include <cstddef>
#include <cstring>
#include <span>
#include <stdexcept>
#include <vk_mem_alloc.h>

#include "vulkan_barriers.hpp"

namespace aurore::rhi {

VulkanBindlessDescriptors::VulkanBindlessDescriptors(VkDevice device, VmaAllocator allocator)
    : device_(device), allocator_(allocator) {
    // Binding 0: combined image/sampler array, fixed count kMaxTextures,
    // update-after-bind + partially-bound so unused slots don't need to
    // be written before use. Binding index is kBindlessDescriptorBinding
    // (descriptor.hpp) — the single source of truth shaders must match
    // (see samples/textured_mesh_demo/main.cpp's reflection-based
    // validation, spec 0005 T015).
    //
    // Not VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT (removed
    // by spec 0006 T005, which added binding 1 below): Vulkan requires
    // that flag only be used on the highest-numbered binding in the set
    // (VUID-VkDescriptorSetLayoutBindingFlagsCreateInfo-pBindingFlags-
    // 03004), which binding 0 no longer is. This was never a functional
    // requirement anyway — every allocation already requested exactly
    // kMaxTextures descriptors (the "variable" count was always the
    // fixed maximum), so dropping the flag changes no behavior;
    // PARTIALLY_BOUND alone is what actually allows unwritten slots.
    VkDescriptorSetLayoutBinding texture_binding{};
    texture_binding.binding = kBindlessDescriptorBinding;
    texture_binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    texture_binding.descriptorCount = kMaxTextures;
    texture_binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Binding 1 (spec 0006 T005): single fixed-capacity storage buffer
    // holding kMaxMaterials material parameter structs. Fixed
    // descriptorCount of 1 — there is exactly one descriptor here; the
    // "array" lives inside the buffer, indexed in the shader by
    // material_index, not as separate descriptor array elements.
    VkDescriptorSetLayoutBinding material_binding{};
    material_binding.binding = kMaterialBufferDescriptorBinding;
    material_binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    material_binding.descriptorCount = 1;
    material_binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Binding 2 (spec 0008 T007 - replaces M7's single-instance
    // LightParams UBO): fixed-capacity storage buffer holding up to
    // kMaxLights light entries. A STORAGE_BUFFER, not a uniform buffer -
    // there can now be many lights, indexed by the light-culling
    // compute pass and the fragment shader's per-cluster light index
    // list (see descriptor.hpp/plan.md).
    VkDescriptorSetLayoutBinding light_binding{};
    light_binding.binding = kLightBufferDescriptorBinding;
    light_binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    light_binding.descriptorCount = 1;
    light_binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    // Binding 3 (spec 0008 T007): cluster range buffer, one
    // `ClusterLightRange` (offset, count) per cluster cell. GPU-internal
    // - written only by the light-culling compute pass, read only by
    // the fragment shader; never CPU-writable.
    VkDescriptorSetLayoutBinding cluster_range_binding{};
    cluster_range_binding.binding = kClusterRangeBufferDescriptorBinding;
    cluster_range_binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    cluster_range_binding.descriptorCount = 1;
    cluster_range_binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    // Binding 4 (spec 0008 T007): flat light index list buffer, sliced
    // per cluster via the cluster range buffer above. Same GPU-internal,
    // compute-pass-written-only nature as binding 3.
    VkDescriptorSetLayoutBinding light_index_list_binding{};
    light_index_list_binding.binding = kLightIndexListBufferDescriptorBinding;
    light_index_list_binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    light_index_list_binding.descriptorCount = 1;
    light_index_list_binding.stageFlags =
        VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    // Binding 5 (spec 0009 T009): per-cascade shadow view-projection
    // storage buffer, kCascadeCount entries, mirrors binding 2 (light
    // data)'s shape - fragment-shader-only (only the color pass's
    // fragment shader reads cascade data for shadow sampling, unlike
    // the light buffer which the compute pass also reads).
    VkDescriptorSetLayoutBinding shadow_cascade_binding{};
    shadow_cascade_binding.binding = kShadowCascadeBufferDescriptorBinding;
    shadow_cascade_binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    shadow_cascade_binding.descriptorCount = 1;
    // Compute too since 0036:T002: the fog injection pass shadows each froxel (ADR-0034 section 4).
    shadow_cascade_binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    // Binding 6 (spec 0009 T007): the shadow map depth image array,
    // sampled via a dedicated comparison sampler (shadow_sampler_
    // below), distinct from binding 0's bindless texture array. Left
    // PARTIALLY_BOUND (like binding 0) at layout-creation time, but
    // always written before first use in practice: VulkanDevice creates
    // the real shadow map image array and calls bind_shadow_map_array()
    // at device-init time (spec 0009 T009).
    VkDescriptorSetLayoutBinding shadow_map_binding{};
    shadow_map_binding.binding = kShadowMapArrayDescriptorBinding;
    shadow_map_binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    shadow_map_binding.descriptorCount = 1;
    shadow_map_binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    // Bindings 7-9 (0024:T001, ADR-0023 section 4): the device-global HDR environment, written
    // like the shadow map (one engine-wide resource, no bindless slot). 7 is the prefiltered
    // specular cube and 8 the split-sum BRDF lookup, both combined image/samplers sampled with the
    // device's clamp-to-edge environment sampler; 9 is the EnvironmentParams storage buffer. The
    // images start as 1 x 1 placeholders written by the device at init, so they are always valid.
    VkDescriptorSetLayoutBinding environment_specular_binding{};
    environment_specular_binding.binding = kEnvironmentSpecularDescriptorBinding;
    environment_specular_binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    environment_specular_binding.descriptorCount = 1;
    environment_specular_binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutBinding environment_brdf_binding{};
    environment_brdf_binding.binding = kEnvironmentBrdfLookupDescriptorBinding;
    environment_brdf_binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    environment_brdf_binding.descriptorCount = 1;
    environment_brdf_binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutBinding environment_params_binding{};
    environment_params_binding.binding = kEnvironmentParamsDescriptorBinding;
    environment_params_binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    environment_params_binding.descriptorCount = 1;
    // Compute too since 0036:T002: the fog injection pass reads the sky ambient and the exposure.
    environment_params_binding.stageFlags =
        VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    // The device-global atmosphere lookups (ADR-0033 section 2, 0035:T001): bindings 10 to 13,
    // combined image/samplers with the environment's clamp-to-edge sampler, read by compute (the
    // atmosphere's own passes) and fragment shaders; always valid through the device's
    // placeholders, rewritten only at a frame start like the environment images.
    const auto atmosphere_binding = [](std::uint32_t binding) {
        VkDescriptorSetLayoutBinding result{};
        result.binding = binding;
        result.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        result.descriptorCount = 1;
        result.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        return result;
    };

    // Binding 14 (0035:T001a): the AtmosphereParams storage buffer, written like the
    // environment record (binding 9) but read by compute and fragment shaders like 10 to 13.
    VkDescriptorSetLayoutBinding atmosphere_params_binding{};
    atmosphere_params_binding.binding = kAtmosphereParamsDescriptorBinding;
    atmosphere_params_binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    atmosphere_params_binding.descriptorCount = 1;
    atmosphere_params_binding.stageFlags =
        VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    // Bindings 15 and 16 (ADR-0034 section 6, 0036:T002): the integrated fog volume, a combined
    // image/sampler like the atmosphere lookups, and the FogParams storage buffer like binding 14.
    VkDescriptorSetLayoutBinding fog_params_binding = atmosphere_params_binding;
    fog_params_binding.binding = kFogParamsDescriptorBinding;

    // Binding 17 (ADR-0035 section 6, 0037:T002a): the TerrainParams storage buffer, like 16.
    VkDescriptorSetLayoutBinding terrain_params_binding = atmosphere_params_binding;
    terrain_params_binding.binding = kTerrainParamsDescriptorBinding;

    // Binding 18 (ADR-0037 section 8, 0038:T003): the VegetationParams storage buffer, like 17,
    // also read by the plants' vertex stages for the wind (0038:T003a).
    VkDescriptorSetLayoutBinding vegetation_params_binding = atmosphere_params_binding;
    vegetation_params_binding.binding = kVegetationParamsDescriptorBinding;
    vegetation_params_binding.stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;

    const std::array<VkDescriptorSetLayoutBinding, 19> bindings{
        texture_binding,
        material_binding,
        light_binding,
        cluster_range_binding,
        light_index_list_binding,
        shadow_cascade_binding,
        shadow_map_binding,
        environment_specular_binding,
        environment_brdf_binding,
        environment_params_binding,
        atmosphere_binding(kAtmosphereTransmittanceDescriptorBinding),
        atmosphere_binding(kAtmosphereMultiScatteringDescriptorBinding),
        atmosphere_binding(kAtmosphereSkyViewDescriptorBinding),
        atmosphere_binding(kAtmosphereAerialPerspectiveDescriptorBinding),
        atmosphere_params_binding,
        atmosphere_binding(kFogVolumeDescriptorBinding),
        fog_params_binding,
        terrain_params_binding,
        vegetation_params_binding};

    const std::array<VkDescriptorBindingFlags, 19> binding_flags{
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
        VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
    };

    VkDescriptorSetLayoutBindingFlagsCreateInfo binding_flags_info{};
    binding_flags_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
    binding_flags_info.bindingCount = static_cast<std::uint32_t>(binding_flags.size());
    binding_flags_info.pBindingFlags = binding_flags.data();

    VkDescriptorSetLayoutCreateInfo layout_info{};
    layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout_info.pNext = &binding_flags_info;
    layout_info.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    layout_info.bindingCount = static_cast<std::uint32_t>(bindings.size());
    layout_info.pBindings = bindings.data();

    VK_CHECK(vkCreateDescriptorSetLayout(device_, &layout_info, nullptr, &layout_));

    const std::array<VkDescriptorPoolSize, 2> pool_sizes{
        VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                             // +1: shadow map array (binding 6), +2: the environment cube and
                             // BRDF lookup (7, 8), +4: the atmosphere lookups (10 to 13), +1:
                             // the fog volume (15)
                             .descriptorCount = kMaxTextures + 1 + 2 + 4 + 1},
        VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             .descriptorCount = 10}, // materials, lights, cluster ranges,
                                                     // light index list, cascades, environment
                                                     // params, atmosphere params, fog params,
                                                     // terrain params, vegetation params
    };

    VkDescriptorPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    pool_info.maxSets = 1;
    pool_info.poolSizeCount = static_cast<std::uint32_t>(pool_sizes.size());
    pool_info.pPoolSizes = pool_sizes.data();

    VK_CHECK(vkCreateDescriptorPool(device_, &pool_info, nullptr, &pool_));

    // No VkDescriptorSetVariableDescriptorCountAllocateInfo needed:
    // neither binding uses VARIABLE_DESCRIPTOR_COUNT anymore (see
    // comment above), so both descriptor counts are fixed by the layout
    // itself at allocation time.
    VkDescriptorSetAllocateInfo alloc_info{};
    alloc_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    alloc_info.descriptorPool = pool_;
    alloc_info.descriptorSetCount = 1;
    alloc_info.pSetLayouts = &layout_;

    VK_CHECK(vkAllocateDescriptorSets(device_, &alloc_info, &set_));

    AURORE_LOG_INFO("RHI", "Bindless descriptor set allocated ({} combined-image-sampler slots).",
                    kMaxTextures);

    // Material parameter storage buffer (spec 0006 T005): one buffer,
    // sized for kMaxMaterials elements, persistently mapped
    // (VMA_ALLOCATION_CREATE_MAPPED_BIT) so writes are plain memcpy's
    // (write_material()) — mirrors the CpuToGpu buffer pattern already
    // used elsewhere in this codebase (vulkan_resources.cpp), created
    // here instead because it is owned by the descriptor set's lifetime,
    // not by VulkanResourceManager's handle-based buffer bookkeeping.
    VkBufferCreateInfo material_buffer_info{};
    material_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    material_buffer_info.size = kMaxMaterials * kMaterialParamsStride;
    material_buffer_info.usage =
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    material_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo material_alloc_info{};
    material_alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    material_alloc_info.flags =
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

    VmaAllocationInfo material_alloc_result{};
    VK_CHECK(vmaCreateBuffer(allocator_, &material_buffer_info, &material_alloc_info,
                             &material_buffer_, &material_allocation_, &material_alloc_result));
    material_buffer_mapped_ = material_alloc_result.pMappedData;

    // Zero-initialize (spec 0006 T007): a slot's contents are otherwise
    // undefined until a real MaterialInstance writes into it. A zeroed
    // MaterialParams (albedo=(0,0,0,0), roughness=0, metallic=0, every texture index 0, which
    // is a valid index, not kInvalidBindlessIndex) is at least deterministic - never reads
    // driver/allocator-dependent garbage - even though it is not a "correct-looking" default
    // material on its own (deliberately not this RHI layer's job to define what a sensible
    // default material looks like; that is engine/materials' concern once it exists).
    std::memset(material_buffer_mapped_, 0, static_cast<std::size_t>(material_buffer_info.size));

    VkDescriptorBufferInfo material_buffer_write_info{};
    material_buffer_write_info.buffer = material_buffer_;
    material_buffer_write_info.offset = 0;
    material_buffer_write_info.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet material_write{};
    material_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    material_write.dstSet = set_;
    material_write.dstBinding = kMaterialBufferDescriptorBinding;
    material_write.descriptorCount = 1;
    material_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    material_write.pBufferInfo = &material_buffer_write_info;

    vkUpdateDescriptorSets(device_, 1, &material_write, 0, nullptr);

    AURORE_LOG_INFO("RHI", "Material parameter storage buffer allocated ({} slots, {} bytes each).",
                    kMaxMaterials, kMaterialParamsStride);

    // Scene light data storage buffer (spec 0008 T007 - replaces M7's
    // single-instance light uniform buffer): kMaxLights elements,
    // persistently mapped (the mapping is only used for the zeroed
    // placeholder written once here; afterwards the GPU buffer is updated
    // by record_pending_uploads()) - Device::update_lights() (hardcoded
    // light values, set once at startup by sample code) queues the
    // data that replaces it before the first frame that depends on
    // lighting is rendered. Vulkan-free (this class does not know about
    // aurore::lighting::LightData, only its byte size,
    // kLightDataStride, per ADR-0003).
    VkBufferCreateInfo light_buffer_info{};
    light_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    light_buffer_info.size = kMaxLights * kLightDataStride;
    light_buffer_info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    light_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo light_alloc_info{};
    light_alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    light_alloc_info.flags =
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

    VmaAllocationInfo light_alloc_result{};
    VK_CHECK(vmaCreateBuffer(allocator_, &light_buffer_info, &light_alloc_info, &light_buffer_,
                             &light_allocation_, &light_alloc_result));
    light_buffer_mapped_ = light_alloc_result.pMappedData;
    std::memset(light_buffer_mapped_, 0, static_cast<std::size_t>(light_buffer_info.size));

    VkDescriptorBufferInfo light_buffer_write_info{};
    light_buffer_write_info.buffer = light_buffer_;
    light_buffer_write_info.offset = 0;
    light_buffer_write_info.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet light_write{};
    light_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    light_write.dstSet = set_;
    light_write.dstBinding = kLightBufferDescriptorBinding;
    light_write.descriptorCount = 1;
    light_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    light_write.pBufferInfo = &light_buffer_write_info;

    vkUpdateDescriptorSets(device_, 1, &light_write, 0, nullptr);

    AURORE_LOG_INFO("RHI", "Light data storage buffer allocated ({} lights, {} bytes each).",
                    kMaxLights, kLightDataStride);

    // Per-cascade shadow view-projection storage buffer (spec 0009
    // T009) - kCascadeCount elements, persistently mapped, zero-
    // initialized at creation (mirrors the light data buffer above
    // exactly). VulkanDevice::update_shadow_cascades() queues new data that
    // record_pending_uploads() copies into it at the start of a frame
    // once per frame (the camera moves every frame - no caching).
    VkBufferCreateInfo shadow_cascade_buffer_info{};
    shadow_cascade_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    shadow_cascade_buffer_info.size = kCascadeCount * kShadowCascadeDataStride;
    shadow_cascade_buffer_info.usage =
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    shadow_cascade_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo shadow_cascade_alloc_info{};
    shadow_cascade_alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    shadow_cascade_alloc_info.flags =
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

    VmaAllocationInfo shadow_cascade_alloc_result{};
    VK_CHECK(vmaCreateBuffer(allocator_, &shadow_cascade_buffer_info, &shadow_cascade_alloc_info,
                             &shadow_cascade_buffer_, &shadow_cascade_allocation_,
                             &shadow_cascade_alloc_result));
    shadow_cascade_buffer_mapped_ = shadow_cascade_alloc_result.pMappedData;
    // Initialize every cascade slot to an identity view_projection with
    // an effectively-infinite far_split_depth (spec 0009 T012 finding,
    // mirrors T009's cluster/light-index buffer zero-init precedent) -
    // NOT a zeroed buffer. Samples that never call
    // update_shadow_cascades() (textured_mesh_demo, pbr_demo,
    // triangle_demo - only lighting_demo does) still share this same
    // fragment shader, which now unconditionally samples this buffer;
    // an all-zero view_projection is a singular matrix, producing a
    // divide-by-zero (NaN) light-space transform that would corrupt
    // every fragment's color - a real regression, not a hypothetical
    // one. An identity matrix instead transforms world positions to
    // themselves, which for any realistic scene falls outside the
    // shadow map's [-1, 1] light-space NDC range and safely samples the
    // comparison sampler's CLAMP_TO_BORDER max-depth border (T007) -
    // comparing as "not in shadow" (shadow factor ~1.0), a safe,
    // NaN-free fallback.
    {
        constexpr float kIdentityViewProjection[16] = {
            1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F,
        };
        constexpr float kEffectivelyInfiniteFarSplitDepth = 3.402823466e38F; // FLT_MAX
        constexpr float kPadding[3] = {0.0F, 0.0F, 0.0F};

        auto* destination = static_cast<std::byte*>(shadow_cascade_buffer_mapped_);
        for (std::uint32_t i = 0; i < kCascadeCount; ++i) {
            std::byte* slot =
                destination + (static_cast<VkDeviceSize>(i) * kShadowCascadeDataStride);
            std::memcpy(slot, kIdentityViewProjection, sizeof(kIdentityViewProjection));
            std::memcpy(slot + sizeof(kIdentityViewProjection), &kEffectivelyInfiniteFarSplitDepth,
                        sizeof(float));
            std::memcpy(slot + sizeof(kIdentityViewProjection) + sizeof(float), kPadding,
                        sizeof(kPadding));
        }
    }

    VkDescriptorBufferInfo shadow_cascade_buffer_write_info{};
    shadow_cascade_buffer_write_info.buffer = shadow_cascade_buffer_;
    shadow_cascade_buffer_write_info.offset = 0;
    shadow_cascade_buffer_write_info.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet shadow_cascade_write{};
    shadow_cascade_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    shadow_cascade_write.dstSet = set_;
    shadow_cascade_write.dstBinding = kShadowCascadeBufferDescriptorBinding;
    shadow_cascade_write.descriptorCount = 1;
    shadow_cascade_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    shadow_cascade_write.pBufferInfo = &shadow_cascade_buffer_write_info;

    vkUpdateDescriptorSets(device_, 1, &shadow_cascade_write, 0, nullptr);

    AURORE_LOG_INFO("RHI", "Shadow cascade storage buffer allocated ({} cascades, {} bytes each).",
                    kCascadeCount, kShadowCascadeDataStride);

    // The EnvironmentParams record (0024:T001, binding 9): one record, zero-initialised so a
    // renderer that never calls update_environment() reads `has_environment` = 0 and keeps the
    // constant ambient. The mapping is only used to zero the buffer; afterwards the GPU buffer
    // is updated by record_pending_uploads(), like the light buffer.
    VkBufferCreateInfo environment_buffer_info{};
    environment_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    environment_buffer_info.size = kEnvironmentParamsSize;
    environment_buffer_info.usage =
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    environment_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo environment_alloc_info{};
    environment_alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    environment_alloc_info.flags =
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo environment_alloc_result{};
    VK_CHECK(vmaCreateBuffer(allocator_, &environment_buffer_info, &environment_alloc_info,
                             &environment_params_buffer_, &environment_params_allocation_,
                             &environment_alloc_result));
    std::memset(environment_alloc_result.pMappedData, 0, kEnvironmentParamsSize);
    VK_CHECK(vmaFlushAllocation(allocator_, environment_params_allocation_, 0, VK_WHOLE_SIZE));

    VkDescriptorBufferInfo environment_buffer_write_info{};
    environment_buffer_write_info.buffer = environment_params_buffer_;
    environment_buffer_write_info.offset = 0;
    environment_buffer_write_info.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet environment_params_write{};
    environment_params_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    environment_params_write.dstSet = set_;
    environment_params_write.dstBinding = kEnvironmentParamsDescriptorBinding;
    environment_params_write.descriptorCount = 1;
    environment_params_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    environment_params_write.pBufferInfo = &environment_buffer_write_info;

    vkUpdateDescriptorSets(device_, 1, &environment_params_write, 0, nullptr);

    AURORE_LOG_INFO("RHI", "Environment parameter storage buffer allocated ({} bytes, zeroed).",
                    kEnvironmentParamsSize);

    // The AtmosphereParams record (0035:T001a, binding 14): created, zeroed and updated exactly
    // like the environment record above, so a renderer that never calls update_atmosphere()
    // reads flags = 0 (no atmosphere).
    VkBufferCreateInfo atmosphere_buffer_info{};
    atmosphere_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    atmosphere_buffer_info.size = kAtmosphereParamsSize;
    atmosphere_buffer_info.usage =
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    atmosphere_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationInfo atmosphere_alloc_result{};
    VK_CHECK(vmaCreateBuffer(allocator_, &atmosphere_buffer_info, &environment_alloc_info,
                             &atmosphere_params_buffer_, &atmosphere_params_allocation_,
                             &atmosphere_alloc_result));
    std::memset(atmosphere_alloc_result.pMappedData, 0, kAtmosphereParamsSize);
    VK_CHECK(vmaFlushAllocation(allocator_, atmosphere_params_allocation_, 0, VK_WHOLE_SIZE));

    VkDescriptorBufferInfo atmosphere_buffer_write_info{};
    atmosphere_buffer_write_info.buffer = atmosphere_params_buffer_;
    atmosphere_buffer_write_info.offset = 0;
    atmosphere_buffer_write_info.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet atmosphere_params_write{};
    atmosphere_params_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    atmosphere_params_write.dstSet = set_;
    atmosphere_params_write.dstBinding = kAtmosphereParamsDescriptorBinding;
    atmosphere_params_write.descriptorCount = 1;
    atmosphere_params_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    atmosphere_params_write.pBufferInfo = &atmosphere_buffer_write_info;

    vkUpdateDescriptorSets(device_, 1, &atmosphere_params_write, 0, nullptr);

    AURORE_LOG_INFO("RHI", "Atmosphere parameter storage buffer allocated ({} bytes, zeroed).",
                    kAtmosphereParamsSize);

    // The FogParams record (0036:T002, binding 16): created, zeroed and updated exactly like the
    // atmosphere record above, so a renderer that never calls update_fog() reads flags = 0.
    VkBufferCreateInfo fog_buffer_info = atmosphere_buffer_info;
    fog_buffer_info.size = kFogParamsSize;
    VmaAllocationInfo fog_alloc_result{};
    VK_CHECK(vmaCreateBuffer(allocator_, &fog_buffer_info, &environment_alloc_info,
                             &fog_params_buffer_, &fog_params_allocation_, &fog_alloc_result));
    std::memset(fog_alloc_result.pMappedData, 0, kFogParamsSize);
    VK_CHECK(vmaFlushAllocation(allocator_, fog_params_allocation_, 0, VK_WHOLE_SIZE));

    VkDescriptorBufferInfo fog_buffer_write_info{};
    fog_buffer_write_info.buffer = fog_params_buffer_;
    fog_buffer_write_info.offset = 0;
    fog_buffer_write_info.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet fog_params_write = atmosphere_params_write;
    fog_params_write.dstBinding = kFogParamsDescriptorBinding;
    fog_params_write.pBufferInfo = &fog_buffer_write_info;
    vkUpdateDescriptorSets(device_, 1, &fog_params_write, 0, nullptr);

    AURORE_LOG_INFO("RHI", "Fog parameter storage buffer allocated ({} bytes, zeroed).",
                    kFogParamsSize);

    // The TerrainParams record (0037:T002a, binding 17): created, zeroed and updated exactly like
    // the fog record above, so a renderer that never calls update_terrain() reads flags = 0.
    VkBufferCreateInfo terrain_buffer_info = atmosphere_buffer_info;
    terrain_buffer_info.size = kTerrainParamsSize;
    VmaAllocationInfo terrain_alloc_result{};
    VK_CHECK(vmaCreateBuffer(allocator_, &terrain_buffer_info, &environment_alloc_info,
                             &terrain_params_buffer_, &terrain_params_allocation_,
                             &terrain_alloc_result));
    std::memset(terrain_alloc_result.pMappedData, 0, kTerrainParamsSize);
    VK_CHECK(vmaFlushAllocation(allocator_, terrain_params_allocation_, 0, VK_WHOLE_SIZE));

    VkDescriptorBufferInfo terrain_buffer_write_info{};
    terrain_buffer_write_info.buffer = terrain_params_buffer_;
    terrain_buffer_write_info.offset = 0;
    terrain_buffer_write_info.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet terrain_params_write = atmosphere_params_write;
    terrain_params_write.dstBinding = kTerrainParamsDescriptorBinding;
    terrain_params_write.pBufferInfo = &terrain_buffer_write_info;
    vkUpdateDescriptorSets(device_, 1, &terrain_params_write, 0, nullptr);

    AURORE_LOG_INFO("RHI", "Terrain parameter storage buffer allocated ({} bytes, zeroed).",
                    kTerrainParamsSize);

    // The VegetationParams record (0038:T003, binding 18): created, zeroed and updated exactly
    // like the terrain record above, so a renderer that never calls update_vegetation() reads no
    // views.
    VkBufferCreateInfo vegetation_buffer_info = atmosphere_buffer_info;
    vegetation_buffer_info.size = kVegetationParamsSize;
    VmaAllocationInfo vegetation_alloc_result{};
    VK_CHECK(vmaCreateBuffer(allocator_, &vegetation_buffer_info, &environment_alloc_info,
                             &vegetation_params_buffer_, &vegetation_params_allocation_,
                             &vegetation_alloc_result));
    std::memset(vegetation_alloc_result.pMappedData, 0, kVegetationParamsSize);
    VK_CHECK(vmaFlushAllocation(allocator_, vegetation_params_allocation_, 0, VK_WHOLE_SIZE));

    VkDescriptorBufferInfo vegetation_buffer_write_info{};
    vegetation_buffer_write_info.buffer = vegetation_params_buffer_;
    vegetation_buffer_write_info.offset = 0;
    vegetation_buffer_write_info.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet vegetation_params_write = atmosphere_params_write;
    vegetation_params_write.dstBinding = kVegetationParamsDescriptorBinding;
    vegetation_params_write.pBufferInfo = &vegetation_buffer_write_info;
    vkUpdateDescriptorSets(device_, 1, &vegetation_params_write, 0, nullptr);

    AURORE_LOG_INFO("RHI", "Vegetation parameter storage buffer allocated ({} bytes, zeroed).",
                    kVegetationParamsSize);

    create_upload_staging();

    // Cluster range + light index list buffers (spec 0008 T007):
    // written by the light-culling compute pass, read by the fragment
    // shader. Made host-visible/mapped and zero-initialized at creation
    // (spec 0008 T009 finding) rather than device-local-only: samples
    // that never dispatch the culling compute pass (textured_mesh_demo,
    // pbr_demo - only lighting_demo does) would otherwise leave these
    // buffers with undefined contents, which the fragment shader reads
    // as arbitrary (offset, count) pairs - a real correctness hazard,
    // not just a cosmetic one. Zeroed content reads as "zero point
    // lights in every cluster" everywhere, which is safe and correct
    // for any sample that doesn't run culling (falls back to the
    // always-on directional light only, matching pre-M8 behavior).
    VkBufferCreateInfo cluster_range_buffer_info{};
    cluster_range_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    cluster_range_buffer_info.size = kClusterCount * kClusterLightRangeStride;
    cluster_range_buffer_info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    cluster_range_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo cpu_visible_alloc_info{};
    cpu_visible_alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    cpu_visible_alloc_info.flags =
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

    VmaAllocationInfo cluster_range_alloc_result{};
    VK_CHECK(vmaCreateBuffer(allocator_, &cluster_range_buffer_info, &cpu_visible_alloc_info,
                             &cluster_range_buffer_, &cluster_range_allocation_,
                             &cluster_range_alloc_result));
    std::memset(cluster_range_alloc_result.pMappedData, 0,
                static_cast<std::size_t>(cluster_range_buffer_info.size));

    VkDescriptorBufferInfo cluster_range_write_info{};
    cluster_range_write_info.buffer = cluster_range_buffer_;
    cluster_range_write_info.offset = 0;
    cluster_range_write_info.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet cluster_range_write{};
    cluster_range_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    cluster_range_write.dstSet = set_;
    cluster_range_write.dstBinding = kClusterRangeBufferDescriptorBinding;
    cluster_range_write.descriptorCount = 1;
    cluster_range_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    cluster_range_write.pBufferInfo = &cluster_range_write_info;

    vkUpdateDescriptorSets(device_, 1, &cluster_range_write, 0, nullptr);

    VkBufferCreateInfo light_index_list_buffer_info{};
    light_index_list_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    light_index_list_buffer_info.size = kLightIndexListCapacity * kLightIndexStride;
    light_index_list_buffer_info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    light_index_list_buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationInfo light_index_list_alloc_result{};
    VK_CHECK(vmaCreateBuffer(allocator_, &light_index_list_buffer_info, &cpu_visible_alloc_info,
                             &light_index_list_buffer_, &light_index_list_allocation_,
                             &light_index_list_alloc_result));
    std::memset(light_index_list_alloc_result.pMappedData, 0,
                static_cast<std::size_t>(light_index_list_buffer_info.size));

    VkDescriptorBufferInfo light_index_list_write_info{};
    light_index_list_write_info.buffer = light_index_list_buffer_;
    light_index_list_write_info.offset = 0;
    light_index_list_write_info.range = VK_WHOLE_SIZE;

    VkWriteDescriptorSet light_index_list_write{};
    light_index_list_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    light_index_list_write.dstSet = set_;
    light_index_list_write.dstBinding = kLightIndexListBufferDescriptorBinding;
    light_index_list_write.descriptorCount = 1;
    light_index_list_write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    light_index_list_write.pBufferInfo = &light_index_list_write_info;

    vkUpdateDescriptorSets(device_, 1, &light_index_list_write, 0, nullptr);

    AURORE_LOG_INFO("RHI",
                    "Cluster range ({} clusters) + light index list ({} capacity) buffers "
                    "allocated.",
                    kClusterCount, kLightIndexListCapacity);

    // Shadow map comparison sampler (spec 0009 T007): hardware PCF via
    // VK_COMPARE_OP_LESS, CLAMP_TO_BORDER with a max-depth (1.0,
    // VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE) border color so samples
    // outside the shadow map's frustum compare as "not in shadow" (the
    // reference depth is always < 1.0 for any real fragment, so the
    // comparison succeeds at the border - fully lit, not falsely
    // shadowed). Distinct from VulkanResourceManager's shared bindless
    // sampler (linear/repeat, compareEnable = VK_FALSE) - a genuinely
    // new sampler kind for this engine (research.md).
    VkSamplerCreateInfo shadow_sampler_info{};
    shadow_sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    shadow_sampler_info.magFilter = VK_FILTER_LINEAR;
    shadow_sampler_info.minFilter = VK_FILTER_LINEAR;
    shadow_sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    shadow_sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shadow_sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shadow_sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shadow_sampler_info.anisotropyEnable = VK_FALSE;
    shadow_sampler_info.maxAnisotropy = 1.0F;
    shadow_sampler_info.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    shadow_sampler_info.unnormalizedCoordinates = VK_FALSE;
    shadow_sampler_info.compareEnable = VK_TRUE;
    shadow_sampler_info.compareOp = VK_COMPARE_OP_LESS;
    shadow_sampler_info.minLod = 0.0F;
    shadow_sampler_info.maxLod = 0.0F;

    VK_CHECK(vkCreateSampler(device_, &shadow_sampler_info, nullptr, &shadow_sampler_));

    AURORE_LOG_INFO("RHI", "Shadow map comparison sampler created (binding {}).",
                    kShadowMapArrayDescriptorBinding);
}

void VulkanBindlessDescriptors::create_upload_staging() {
    // Per-frame-slot staging for light/cascade uploads (see
    // record_pending_uploads()) and the CPU-side pending blocks.
    pending_lights_.assign(static_cast<std::size_t>(kMaxLights * kLightDataStride), std::byte{0});
    pending_shadow_cascades_.assign(
        static_cast<std::size_t>(kCascadeCount * kShadowCascadeDataStride), std::byte{0});
    pending_environment_.assign(kEnvironmentParamsSize, std::byte{0});
    pending_atmosphere_.assign(kAtmosphereParamsSize, std::byte{0});
    pending_fog_.assign(kFogParamsSize, std::byte{0});
    pending_terrain_.assign(kTerrainParamsSize, std::byte{0});
    pending_vegetation_.assign(kVegetationParamsSize, std::byte{0});
    for (UploadStaging& staging : upload_staging_) {
        VkBufferCreateInfo staging_info{};
        staging_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        staging_info.size =
            kMaxLights * kLightDataStride + kCascadeCount * kShadowCascadeDataStride +
            kMaxMaterials * kMaterialParamsStride + kEnvironmentParamsSize + kAtmosphereParamsSize +
            kFogParamsSize + kTerrainParamsSize + kVegetationParamsSize;
        staging_info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        staging_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo staging_alloc_info{};
        staging_alloc_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        staging_alloc_info.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                   VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo staging_result{};
        VK_CHECK(vmaCreateBuffer(allocator_, &staging_info, &staging_alloc_info, &staging.buffer,
                                 &staging.allocation, &staging_result));
        staging.mapped = staging_result.pMappedData;
    }
}

VulkanBindlessDescriptors::~VulkanBindlessDescriptors() {
    for (UploadStaging& staging : upload_staging_) {
        if (staging.buffer != VK_NULL_HANDLE) {
            vmaDestroyBuffer(allocator_, staging.buffer, staging.allocation);
            staging = {};
        }
    }
    if (shadow_sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device_, shadow_sampler_, nullptr);
        shadow_sampler_ = VK_NULL_HANDLE;
    }
    if (light_index_list_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, light_index_list_buffer_, light_index_list_allocation_);
        light_index_list_buffer_ = VK_NULL_HANDLE;
        light_index_list_allocation_ = VK_NULL_HANDLE;
    }
    if (cluster_range_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, cluster_range_buffer_, cluster_range_allocation_);
        cluster_range_buffer_ = VK_NULL_HANDLE;
        cluster_range_allocation_ = VK_NULL_HANDLE;
    }
    if (light_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, light_buffer_, light_allocation_);
        light_buffer_ = VK_NULL_HANDLE;
        light_allocation_ = VK_NULL_HANDLE;
        light_buffer_mapped_ = nullptr;
    }
    if (environment_params_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, environment_params_buffer_, environment_params_allocation_);
        environment_params_buffer_ = VK_NULL_HANDLE;
        environment_params_allocation_ = VK_NULL_HANDLE;
    }
    if (atmosphere_params_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, atmosphere_params_buffer_, atmosphere_params_allocation_);
        atmosphere_params_buffer_ = VK_NULL_HANDLE;
        atmosphere_params_allocation_ = VK_NULL_HANDLE;
    }
    if (fog_params_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, fog_params_buffer_, fog_params_allocation_);
        fog_params_buffer_ = VK_NULL_HANDLE;
        fog_params_allocation_ = VK_NULL_HANDLE;
    }
    if (terrain_params_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, terrain_params_buffer_, terrain_params_allocation_);
        terrain_params_buffer_ = VK_NULL_HANDLE;
        terrain_params_allocation_ = VK_NULL_HANDLE;
    }
    if (vegetation_params_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, vegetation_params_buffer_, vegetation_params_allocation_);
        vegetation_params_buffer_ = VK_NULL_HANDLE;
        vegetation_params_allocation_ = VK_NULL_HANDLE;
    }
    if (shadow_cascade_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, shadow_cascade_buffer_, shadow_cascade_allocation_);
        shadow_cascade_buffer_ = VK_NULL_HANDLE;
        shadow_cascade_allocation_ = VK_NULL_HANDLE;
        shadow_cascade_buffer_mapped_ = nullptr;
    }
    if (material_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, material_buffer_, material_allocation_);
        material_buffer_ = VK_NULL_HANDLE;
        material_allocation_ = VK_NULL_HANDLE;
        material_buffer_mapped_ = nullptr;
    }
    if (pool_ != VK_NULL_HANDLE) {
        // Destroying the pool implicitly frees the one set allocated from it.
        vkDestroyDescriptorPool(device_, pool_, nullptr);
        pool_ = VK_NULL_HANDLE;
    }
    if (layout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, layout_, nullptr);
        layout_ = VK_NULL_HANDLE;
    }
}

void VulkanBindlessDescriptors::write_texture(std::uint32_t slot, VkImageView view,
                                              VkSampler sampler) const {
    if (slot >= kMaxTextures) {
        AURORE_LOG_FATAL("RHI", "write_texture: slot ({}) is outside the {} bindless texture slots",
                         slot, kMaxTextures);
        throw std::runtime_error("aurore::rhi: write_texture slot out of range");
    }
    VkDescriptorImageInfo image_info{};
    image_info.sampler = sampler;
    image_info.imageView = view;
    image_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set_;
    write.dstBinding = kBindlessDescriptorBinding;
    write.dstArrayElement = slot;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &image_info;

    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
}

namespace {

// The range and size checks shared by the direct (create) and queued (update) material writes.
void check_material_write(std::uint32_t slot, std::size_t size, const char* operation) {
    if (slot >= VulkanBindlessDescriptors::kMaxMaterials) {
        AURORE_LOG_FATAL("RHI", "{}: slot ({}) is outside the {} material slots", operation, slot,
                         VulkanBindlessDescriptors::kMaxMaterials);
        throw std::runtime_error("aurore::rhi: material write slot out of range");
    }
    if (size != static_cast<std::size_t>(VulkanBindlessDescriptors::kMaterialParamsStride)) {
        AURORE_LOG_FATAL(
            "RHI", "{}: size ({}) does not match kMaterialParamsStride ({})", operation, size,
            static_cast<std::size_t>(VulkanBindlessDescriptors::kMaterialParamsStride));
        throw std::runtime_error("aurore::rhi: material write size mismatch");
    }
}

} // namespace

void VulkanBindlessDescriptors::write_material(std::uint32_t slot, const void* data,
                                               std::size_t size) const {
    check_material_write(slot, size, "write_material");
    auto* destination = static_cast<std::byte*>(material_buffer_mapped_) +
                        (static_cast<VkDeviceSize>(slot) * kMaterialParamsStride);
    std::memcpy(destination, data, size);
}

void VulkanBindlessDescriptors::queue_material_update(std::uint32_t slot, const void* data,
                                                      std::size_t size) {
    check_material_write(slot, size, "update_material");
    pending_materials_.queue(slot, data);
}

void VulkanBindlessDescriptors::write_lights(const void* data, std::uint32_t light_count) {
    if (light_count > kMaxLights) {
        AURORE_LOG_FATAL("RHI", "write_lights: light_count ({}) exceeds kMaxLights ({})",
                         light_count, kMaxLights);
        throw std::runtime_error("aurore::rhi: write_lights light_count exceeds kMaxLights");
    }
    pending_light_bytes_ =
        static_cast<std::size_t>(light_count) * static_cast<std::size_t>(kLightDataStride);
    std::memcpy(pending_lights_.data(), data, pending_light_bytes_);
    lights_dirty_ = true;
}

void VulkanBindlessDescriptors::write_shadow_cascades(const void* data,
                                                      std::uint32_t cascade_count) {
    if (cascade_count > kCascadeCount) {
        AURORE_LOG_FATAL("RHI",
                         "write_shadow_cascades: cascade_count ({}) exceeds kCascadeCount ({})",
                         cascade_count, kCascadeCount);
        throw std::runtime_error(
            "aurore::rhi: write_shadow_cascades cascade_count exceeds kCascadeCount");
    }
    pending_cascade_bytes_ = static_cast<std::size_t>(cascade_count) *
                             static_cast<std::size_t>(kShadowCascadeDataStride);
    std::memcpy(pending_shadow_cascades_.data(), data, pending_cascade_bytes_);
    cascades_dirty_ = true;
}

void VulkanBindlessDescriptors::write_environment_params(const void* data, std::size_t size) {
    if (size != kEnvironmentParamsSize) {
        AURORE_LOG_FATAL("RHI",
                         "update_environment: size ({}) does not match kEnvironmentParamsSize ({})",
                         size, kEnvironmentParamsSize);
        throw std::runtime_error("aurore::rhi: update_environment size mismatch");
    }
    std::memcpy(pending_environment_.data(), data, size);
    environment_dirty_ = true;
}

void VulkanBindlessDescriptors::write_atmosphere_params(const void* data, std::size_t size) {
    if (size != kAtmosphereParamsSize) {
        AURORE_LOG_FATAL("RHI",
                         "update_atmosphere: size ({}) does not match kAtmosphereParamsSize ({})",
                         size, kAtmosphereParamsSize);
        throw std::runtime_error("aurore::rhi: update_atmosphere size mismatch");
    }
    std::memcpy(pending_atmosphere_.data(), data, size);
    atmosphere_dirty_ = true;
}

void VulkanBindlessDescriptors::write_fog_params(const void* data, std::size_t size) {
    if (size != kFogParamsSize) {
        AURORE_LOG_FATAL("RHI", "update_fog: size ({}) does not match kFogParamsSize ({})", size,
                         kFogParamsSize);
        throw std::runtime_error("aurore::rhi: update_fog size mismatch");
    }
    std::memcpy(pending_fog_.data(), data, size);
    fog_dirty_ = true;
}

void VulkanBindlessDescriptors::write_terrain_params(const void* data, std::size_t size) {
    if (size != kTerrainParamsSize) {
        AURORE_LOG_FATAL("RHI", "update_terrain: size ({}) does not match kTerrainParamsSize ({})",
                         size, kTerrainParamsSize);
        throw std::runtime_error("aurore::rhi: update_terrain size mismatch");
    }
    std::memcpy(pending_terrain_.data(), data, size);
    terrain_dirty_ = true;
}

void VulkanBindlessDescriptors::write_vegetation_params(const void* data, std::size_t size) {
    if (size != kVegetationParamsSize) {
        AURORE_LOG_FATAL("RHI",
                         "update_vegetation: size ({}) does not match kVegetationParamsSize ({})",
                         size, kVegetationParamsSize);
        throw std::runtime_error("aurore::rhi: update_vegetation size mismatch");
    }
    std::memcpy(pending_vegetation_.data(), data, size);
    vegetation_dirty_ = true;
}

void VulkanBindlessDescriptors::write_fog_volume(VkImageView view, VkSampler sampler) const {
    const VkDescriptorImageInfo image_info{sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set_;
    write.dstBinding = kFogVolumeDescriptorBinding;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &image_info;
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
}

void VulkanBindlessDescriptors::write_environment_images(VkImageView cube_view,
                                                         VkImageView brdf_lookup_view,
                                                         VkSampler sampler) const {
    std::array<VkDescriptorImageInfo, 2> image_infos{};
    image_infos[0] = {sampler, cube_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    image_infos[1] = {sampler, brdf_lookup_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};

    std::array<VkWriteDescriptorSet, 2> writes{};
    for (std::uint32_t i = 0; i < 2; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set_;
        writes[i].dstBinding = i == 0 ? kEnvironmentSpecularDescriptorBinding
                                      : kEnvironmentBrdfLookupDescriptorBinding;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &image_infos[i];
    }
    vkUpdateDescriptorSets(device_, static_cast<std::uint32_t>(writes.size()), writes.data(), 0,
                           nullptr);
}

void VulkanBindlessDescriptors::write_atmosphere_images(const std::array<VkImageView, 4>& views,
                                                        VkSampler sampler) const {
    constexpr std::array<std::uint32_t, 4> kBindings{
        kAtmosphereTransmittanceDescriptorBinding, kAtmosphereMultiScatteringDescriptorBinding,
        kAtmosphereSkyViewDescriptorBinding, kAtmosphereAerialPerspectiveDescriptorBinding};
    std::array<VkDescriptorImageInfo, 4> image_infos{};
    std::array<VkWriteDescriptorSet, 4> writes{};
    for (std::size_t i = 0; i < views.size(); ++i) {
        image_infos[i] = {sampler, views[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set_;
        writes[i].dstBinding = kBindings[i];
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &image_infos[i];
    }
    vkUpdateDescriptorSets(device_, static_cast<std::uint32_t>(writes.size()), writes.data(), 0,
                           nullptr);
}

void VulkanBindlessDescriptors::record_pending_uploads(VkCommandBuffer cmd,
                                                       std::uint32_t frame_slot,
                                                       VkBuffer diffuse_source,
                                                       VkDeviceSize diffuse_offset) {
    const bool copy_diffuse = diffuse_source != VK_NULL_HANDLE;
    if (!lights_dirty_ && !cascades_dirty_ && !environment_dirty_ && !atmosphere_dirty_ &&
        !fog_dirty_ && !terrain_dirty_ && !vegetation_dirty_ && pending_materials_.empty() &&
        !copy_diffuse) {
        return;
    }
    const UploadStaging& staging = upload_staging_[frame_slot % kUploadSlotCount];
    constexpr VkDeviceSize kLightBlockBytes = kMaxLights * kLightDataStride;
    constexpr VkDeviceSize kCascadeBlockBytes = kCascadeCount * kShadowCascadeDataStride;
    constexpr VkDeviceSize kMaterialBlockOffset = kLightBlockBytes + kCascadeBlockBytes;
    constexpr VkDeviceSize kEnvironmentBlockOffset =
        kMaterialBlockOffset + kMaxMaterials * kMaterialParamsStride;
    constexpr VkDeviceSize kAtmosphereBlockOffset =
        kEnvironmentBlockOffset + kEnvironmentParamsSize;
    constexpr VkDeviceSize kFogBlockOffset = kAtmosphereBlockOffset + kAtmosphereParamsSize;
    constexpr VkDeviceSize kTerrainBlockOffset = kFogBlockOffset + kFogParamsSize;
    constexpr VkDeviceSize kVegetationBlockOffset = kTerrainBlockOffset + kTerrainParamsSize;

    VkBufferCopy light_region{};
    VkBufferCopy cascade_region{};
    bool copy_lights = false;
    bool copy_cascades = false;
    auto* staging_bytes = static_cast<std::byte*>(staging.mapped);
    if (lights_dirty_ && pending_light_bytes_ > 0) {
        std::memcpy(staging_bytes, pending_lights_.data(), pending_light_bytes_);
        light_region = {.srcOffset = 0, .dstOffset = 0, .size = pending_light_bytes_};
        copy_lights = true;
    }
    if (cascades_dirty_ && pending_cascade_bytes_ > 0) {
        std::memcpy(staging_bytes + kLightBlockBytes, pending_shadow_cascades_.data(),
                    pending_cascade_bytes_);
        cascade_region = {
            .srcOffset = kLightBlockBytes, .dstOffset = 0, .size = pending_cascade_bytes_};
        copy_cascades = true;
    }
    VkBufferCopy environment_region{};
    bool copy_environment = false;
    if (environment_dirty_) {
        std::memcpy(staging_bytes + kEnvironmentBlockOffset, pending_environment_.data(),
                    kEnvironmentParamsSize);
        // With a bound diffuse source the CPU record supplies only the bytes after the
        // coefficients: two unordered copies must not write the same bytes (WAW).
        const VkDeviceSize skipped = copy_diffuse ? kEnvironmentDiffuseShSize : 0;
        environment_region = {.srcOffset = kEnvironmentBlockOffset + skipped,
                              .dstOffset = skipped,
                              .size = kEnvironmentParamsSize - skipped};
        copy_environment = true;
    }
    VkBufferCopy atmosphere_region{};
    bool copy_atmosphere = false;
    if (atmosphere_dirty_) {
        std::memcpy(staging_bytes + kAtmosphereBlockOffset, pending_atmosphere_.data(),
                    kAtmosphereParamsSize);
        atmosphere_region = {
            .srcOffset = kAtmosphereBlockOffset, .dstOffset = 0, .size = kAtmosphereParamsSize};
        copy_atmosphere = true;
    }
    VkBufferCopy fog_region{};
    bool copy_fog = false;
    if (fog_dirty_) {
        std::memcpy(staging_bytes + kFogBlockOffset, pending_fog_.data(), kFogParamsSize);
        fog_region = {.srcOffset = kFogBlockOffset, .dstOffset = 0, .size = kFogParamsSize};
        copy_fog = true;
    }
    VkBufferCopy terrain_region{};
    bool copy_terrain = false;
    if (terrain_dirty_) {
        std::memcpy(staging_bytes + kTerrainBlockOffset, pending_terrain_.data(),
                    kTerrainParamsSize);
        terrain_region = {
            .srcOffset = kTerrainBlockOffset, .dstOffset = 0, .size = kTerrainParamsSize};
        copy_terrain = true;
    }
    VkBufferCopy vegetation_region{};
    bool copy_vegetation = false;
    if (vegetation_dirty_) {
        std::memcpy(staging_bytes + kVegetationBlockOffset, pending_vegetation_.data(),
                    kVegetationParamsSize);
        vegetation_region = {
            .srcOffset = kVegetationBlockOffset, .dstOffset = 0, .size = kVegetationParamsSize};
        copy_vegetation = true;
    }
    // The queued material records, as one region per run of consecutive slots.
    pending_materials_.drain_into(staging_bytes + kMaterialBlockOffset, material_ranges_);
    material_copies_.clear();
    for (const PendingMaterialUpdates::Range& range : material_ranges_) {
        const VkDeviceSize offset =
            static_cast<VkDeviceSize>(range.first_slot) * kMaterialParamsStride;
        material_copies_.push_back(
            {.srcOffset = kMaterialBlockOffset + offset,
             .dstOffset = offset,
             .size = static_cast<VkDeviceSize>(range.slot_count) * kMaterialParamsStride});
    }
    lights_dirty_ = false;
    cascades_dirty_ = false;
    environment_dirty_ = false;
    atmosphere_dirty_ = false;
    fog_dirty_ = false;
    terrain_dirty_ = false;
    vegetation_dirty_ = false;
    if (!copy_lights && !copy_cascades && !copy_environment && !copy_atmosphere && !copy_fog &&
        !copy_terrain && !copy_vegetation && material_copies_.empty() && !copy_diffuse) {
        return;
    }
    // No-op on coherent memory; required before the GPU reads non-coherent host memory.
    vmaFlushAllocation(allocator_, staging.allocation, 0, VK_WHOLE_SIZE);

    // The vertex stage reads the vegetation record's wind (0038:T003a).
    constexpr VkPipelineStageFlags2 kShaderStages = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                                                    VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                                                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

    // Every earlier frame's shader reads (and copies) finish before this frame's copy writes. The
    // diffuse source needs no barrier here: the compute job that wrote it released its write to
    // later transfer reads (VulkanComputeJobs::run).
    VkMemoryBarrier2 before_copy{};
    before_copy.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    before_copy.srcStageMask = kShaderStages | VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    before_copy.srcAccessMask =
        VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT;
    before_copy.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    before_copy.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    cmd_pipeline_barrier2(cmd, {}, {}, std::span<const VkMemoryBarrier2>(&before_copy, 1));

    if (copy_lights) {
        vkCmdCopyBuffer(cmd, staging.buffer, light_buffer_, 1, &light_region);
    }
    if (copy_cascades) {
        vkCmdCopyBuffer(cmd, staging.buffer, shadow_cascade_buffer_, 1, &cascade_region);
    }
    if (copy_environment) {
        vkCmdCopyBuffer(cmd, staging.buffer, environment_params_buffer_, 1, &environment_region);
    }
    if (copy_diffuse) {
        const VkBufferCopy diffuse_region{
            .srcOffset = diffuse_offset, .dstOffset = 0, .size = kEnvironmentDiffuseShSize};
        vkCmdCopyBuffer(cmd, diffuse_source, environment_params_buffer_, 1, &diffuse_region);
    }
    if (copy_atmosphere) {
        vkCmdCopyBuffer(cmd, staging.buffer, atmosphere_params_buffer_, 1, &atmosphere_region);
    }
    if (copy_fog) {
        vkCmdCopyBuffer(cmd, staging.buffer, fog_params_buffer_, 1, &fog_region);
    }
    if (copy_terrain) {
        vkCmdCopyBuffer(cmd, staging.buffer, terrain_params_buffer_, 1, &terrain_region);
    }
    if (copy_vegetation) {
        vkCmdCopyBuffer(cmd, staging.buffer, vegetation_params_buffer_, 1, &vegetation_region);
    }
    if (!material_copies_.empty()) {
        vkCmdCopyBuffer(cmd, staging.buffer, material_buffer_,
                        static_cast<std::uint32_t>(material_copies_.size()),
                        material_copies_.data());
    }

    // This frame's shaders read the freshly copied data.
    VkMemoryBarrier2 after_copy{};
    after_copy.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    after_copy.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    after_copy.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    after_copy.dstStageMask = kShaderStages;
    after_copy.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
    cmd_pipeline_barrier2(cmd, {}, {}, std::span<const VkMemoryBarrier2>(&after_copy, 1));
}

void VulkanBindlessDescriptors::write_shadow_map_array(VkImageView view) const {
    VkDescriptorImageInfo image_info{};
    image_info.sampler = shadow_sampler_;
    image_info.imageView = view;
    image_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set_;
    write.dstBinding = kShadowMapArrayDescriptorBinding;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &image_info;

    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
}

} // namespace aurore::rhi
