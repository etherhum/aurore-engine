#include "vulkan_bindless_table.hpp"

#include <aurore/rhi/bind_group.hpp>

#include <algorithm>
#include <array>

namespace aurore::rhi {

VulkanBindlessTable::VulkanBindlessTable(VkDevice device, VkSampler sampler,
                                         std::uint32_t device_limit)
    : device_(device), members_(std::min(kMaxTextures, device_limit)) {
    constexpr VkShaderStageFlags kStages =
        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
    const std::uint32_t capacity = members_.capacity();
    try {
        // Only the last binding of a set may have a variable count.
        static_assert(kBindlessTextureBinding > kBindlessSamplerBinding);
        const std::array<VkDescriptorSetLayoutBinding, 2> bindings{
            VkDescriptorSetLayoutBinding{.binding = kBindlessSamplerBinding,
                                         .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER,
                                         .descriptorCount = 1,
                                         .stageFlags = kStages,
                                         .pImmutableSamplers = &sampler},
            VkDescriptorSetLayoutBinding{.binding = kBindlessTextureBinding,
                                         .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                         .descriptorCount = capacity,
                                         .stageFlags = kStages,
                                         .pImmutableSamplers = nullptr}};
        const std::array<VkDescriptorBindingFlags, 2> flags{
            0, VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT |
                   VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT |
                   VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT};
        VkDescriptorSetLayoutBindingFlagsCreateInfo flags_info{};
        flags_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
        flags_info.bindingCount = static_cast<std::uint32_t>(flags.size());
        flags_info.pBindingFlags = flags.data();
        VkDescriptorSetLayoutCreateInfo layout_info{};
        layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layout_info.pNext = &flags_info;
        layout_info.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
        layout_info.bindingCount = static_cast<std::uint32_t>(bindings.size());
        layout_info.pBindings = bindings.data();
        VK_CHECK(vkCreateDescriptorSetLayout(device_, &layout_info, nullptr, &layout_));

        const std::array<VkDescriptorPoolSize, 2> pool_sizes{
            VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_SAMPLER, .descriptorCount = 1},
            VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                 .descriptorCount = capacity}};
        VkDescriptorPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
        pool_info.maxSets = 1;
        pool_info.poolSizeCount = static_cast<std::uint32_t>(pool_sizes.size());
        pool_info.pPoolSizes = pool_sizes.data();
        VK_CHECK(vkCreateDescriptorPool(device_, &pool_info, nullptr, &pool_));

        VkDescriptorSetVariableDescriptorCountAllocateInfo count_info{};
        count_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_VARIABLE_DESCRIPTOR_COUNT_ALLOCATE_INFO;
        count_info.descriptorSetCount = 1;
        count_info.pDescriptorCounts = &capacity;
        VkDescriptorSetAllocateInfo set_info{};
        set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        set_info.pNext = &count_info;
        set_info.descriptorPool = pool_;
        set_info.descriptorSetCount = 1;
        set_info.pSetLayouts = &layout_;
        VK_CHECK(vkAllocateDescriptorSets(device_, &set_info, &set_));
    } catch (...) {
        destroy();
        throw;
    }
    AURORE_LOG_INFO("RHI", "Bindless table created ({} texture slots, device limit {}).", capacity,
                    device_limit);
}

VulkanBindlessTable::~VulkanBindlessTable() {
    destroy();
}

void VulkanBindlessTable::destroy() noexcept {
    if (pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, pool_, nullptr); // frees its set
        pool_ = VK_NULL_HANDLE;
        set_ = VK_NULL_HANDLE;
    }
    if (layout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, layout_, nullptr);
        layout_ = VK_NULL_HANDLE;
    }
}

std::uint32_t VulkanBindlessTable::add(ImageHandle image, VkImageView view) {
    const std::uint32_t slot = members_.add(image);
    if (slot == kInvalidBindlessIndex) {
        return slot;
    }
    const VkDescriptorImageInfo info{.sampler = VK_NULL_HANDLE,
                                     .imageView = view,
                                     .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set_;
    write.dstBinding = kBindlessTextureBinding;
    write.dstArrayElement = slot;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    write.pImageInfo = &info;
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    return slot;
}

} // namespace aurore::rhi
