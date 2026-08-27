#include "vulkan_descriptors.hpp"

#include <aurore/rhi/descriptor.hpp>

namespace aurore::rhi {

VulkanBindlessDescriptors::VulkanBindlessDescriptors(VkDevice device) : device_(device) {
    // combined image/sampler array, variable count up to kMaxTextures,
    // update-after-bind + partially-bound so unused slots don't need to
    // be written before use. Binding index is kBindlessDescriptorBinding
    // (descriptor.hpp) — the single source of truth shaders must match
    // (see samples/textured_mesh_demo/main.cpp's reflection-based
    // validation, spec 0005 T015).
    VkDescriptorSetLayoutBinding binding{};
    binding.binding = kBindlessDescriptorBinding;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = kMaxTextures;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    const VkDescriptorBindingFlags binding_flags =
        VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT |
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;

    VkDescriptorSetLayoutBindingFlagsCreateInfo binding_flags_info{};
    binding_flags_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
    binding_flags_info.bindingCount = 1;
    binding_flags_info.pBindingFlags = &binding_flags;

    VkDescriptorSetLayoutCreateInfo layout_info{};
    layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout_info.pNext = &binding_flags_info;
    layout_info.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    layout_info.bindingCount = 1;
    layout_info.pBindings = &binding;

    VK_CHECK(vkCreateDescriptorSetLayout(device_, &layout_info, nullptr, &layout_));

    VkDescriptorPoolSize pool_size{};
    pool_size.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    pool_size.descriptorCount = kMaxTextures;

    VkDescriptorPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    pool_info.maxSets = 1;
    pool_info.poolSizeCount = 1;
    pool_info.pPoolSizes = &pool_size;

    VK_CHECK(vkCreateDescriptorPool(device_, &pool_info, nullptr, &pool_));

    const std::uint32_t variable_count = kMaxTextures;
    VkDescriptorSetVariableDescriptorCountAllocateInfo variable_count_info{};
    variable_count_info.sType =
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_VARIABLE_DESCRIPTOR_COUNT_ALLOCATE_INFO;
    variable_count_info.descriptorSetCount = 1;
    variable_count_info.pDescriptorCounts = &variable_count;

    VkDescriptorSetAllocateInfo alloc_info{};
    alloc_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    alloc_info.pNext = &variable_count_info;
    alloc_info.descriptorPool = pool_;
    alloc_info.descriptorSetCount = 1;
    alloc_info.pSetLayouts = &layout_;

    VK_CHECK(vkAllocateDescriptorSets(device_, &alloc_info, &set_));

    AURORE_LOG_INFO("RHI", "Bindless descriptor set allocated ({} combined-image-sampler slots).",
                    kMaxTextures);
}

VulkanBindlessDescriptors::~VulkanBindlessDescriptors() {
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

} // namespace aurore::rhi
