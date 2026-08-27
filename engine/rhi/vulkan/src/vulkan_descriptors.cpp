#include "vulkan_descriptors.hpp"

#include <aurore/rhi/descriptor.hpp>

#include <array>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <vk_mem_alloc.h>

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

    // Binding 2 (spec 0007 T005): single-instance scene light uniform
    // buffer (direction/color/intensity + ambient). A plain
    // VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, not a storage buffer — there is
    // exactly one light for the whole scene, not an array indexed per
    // draw (see descriptor.hpp/plan.md for why this differs from the
    // material buffer's model).
    VkDescriptorSetLayoutBinding light_binding{};
    light_binding.binding = kLightBufferDescriptorBinding;
    light_binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    light_binding.descriptorCount = 1;
    light_binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    const std::array<VkDescriptorSetLayoutBinding, 3> bindings{texture_binding, material_binding,
                                                               light_binding};

    const std::array<VkDescriptorBindingFlags, 3> binding_flags{
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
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

    const std::array<VkDescriptorPoolSize, 3> pool_sizes{
        VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                             .descriptorCount = kMaxTextures},
        VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1},
        VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .descriptorCount = 1},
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
    material_buffer_info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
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
    // undefined until a real MaterialInstance writes into it. A
    // zeroed MaterialParams (albedo=(0,0,0,0), roughness=0,
    // metallic=0, albedo_texture_index=0=not-kInvalidBindlessIndex-but-
    // harmless-since-shaders-check-that-sentinel-explicitly) is at
    // least deterministic - never reads driver/allocator-dependent
    // garbage - even though it is not a "correct-looking" default
    // material on its own (deliberately not this RHI layer's job to
    // define what a sensible default material looks like; that is
    // engine/materials' concern once it exists).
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

    // Scene light uniform buffer (spec 0007 T005): one instance, sized
    // for LightParams, persistently mapped, written once at creation
    // with zeroed placeholder data — Device::update_light() (the actual
    // hardcoded light values, set once at startup by sample code) is
    // expected to overwrite it before the first frame that depends on
    // lighting is rendered. Vulkan-free (this class does not know about
    // aurore::materials::LightParams, only its byte size,
    // kLightParamsSize, per ADR-0003).
    VkBufferCreateInfo light_buffer_info{};
    light_buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    light_buffer_info.size = kLightParamsSize;
    light_buffer_info.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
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
    light_write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    light_write.pBufferInfo = &light_buffer_write_info;

    vkUpdateDescriptorSets(device_, 1, &light_write, 0, nullptr);

    AURORE_LOG_INFO("RHI", "Scene light uniform buffer allocated ({} bytes).", kLightParamsSize);
}

VulkanBindlessDescriptors::~VulkanBindlessDescriptors() {
    if (light_buffer_ != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, light_buffer_, light_allocation_);
        light_buffer_ = VK_NULL_HANDLE;
        light_allocation_ = VK_NULL_HANDLE;
        light_buffer_mapped_ = nullptr;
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

void VulkanBindlessDescriptors::write_material(std::uint32_t slot, const void* data,
                                               std::size_t size) const {
    if (size != static_cast<std::size_t>(kMaterialParamsStride)) {
        AURORE_LOG_FATAL("RHI",
                         "write_material: size ({}) does not match kMaterialParamsStride ({})",
                         size, static_cast<std::size_t>(kMaterialParamsStride));
        throw std::runtime_error("aurore::rhi: write_material size mismatch");
    }
    auto* destination = static_cast<std::byte*>(material_buffer_mapped_) +
                        (static_cast<VkDeviceSize>(slot) * kMaterialParamsStride);
    std::memcpy(destination, data, size);
}

void VulkanBindlessDescriptors::write_light(const void* data, std::size_t size) const {
    if (size != static_cast<std::size_t>(kLightParamsSize)) {
        AURORE_LOG_FATAL("RHI", "write_light: size ({}) does not match kLightParamsSize ({})", size,
                         static_cast<std::size_t>(kLightParamsSize));
        throw std::runtime_error("aurore::rhi: write_light size mismatch");
    }
    std::memcpy(light_buffer_mapped_, data, size);
}

} // namespace aurore::rhi
