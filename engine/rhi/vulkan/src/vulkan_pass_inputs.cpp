#include "vulkan_pass_inputs.hpp"

#include <array>
#include <optional>
#include <stdexcept>

namespace aurore::rhi {

namespace {

constexpr std::uint32_t kPassInputBindingCount = 2;

} // namespace

const char* validate_pass_inputs(const PassInputs& inputs, const VulkanResourceManager& resources) {
    const auto info_of = [&resources](ImageHandle handle) -> std::optional<PassInputImageInfo> {
        const VulkanImageRecord* image = resources.find_image(handle);
        // A sampled image (create_sampled_image) has per-mip views; a texture has several levels.
        if (image == nullptr || !image->mip_views.empty() || image->mip_levels != 1 ||
            image->depth != 1 || image->view == VK_NULL_HANDLE) {
            return std::nullopt;
        }
        return PassInputImageInfo{.format = image->format,
                                  .usage = image->usage,
                                  .width = image->width,
                                  .height = image->height,
                                  .array_layers = image->array_layers};
    };
    return pass_inputs_error(inputs, info_of);
}

VulkanPassInputs::VulkanPassInputs(VkDevice device) : device_(device) {
    try {
        std::array<VkDescriptorSetLayoutBinding, kPassInputBindingCount> bindings{};
        bindings[0].binding = kPassInputColorBinding;
        bindings[1].binding = kPassInputDepthBinding;
        std::array<VkDescriptorBindingFlags, kPassInputBindingCount> flags{};
        for (std::uint32_t i = 0; i < kPassInputBindingCount; ++i) {
            bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            flags[i] = VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT;
        }
        VkDescriptorSetLayoutBindingFlagsCreateInfo flags_info{};
        flags_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
        flags_info.bindingCount = static_cast<std::uint32_t>(flags.size());
        flags_info.pBindingFlags = flags.data();
        VkDescriptorSetLayoutCreateInfo layout_info{};
        layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layout_info.pNext = &flags_info;
        layout_info.bindingCount = static_cast<std::uint32_t>(bindings.size());
        layout_info.pBindings = bindings.data();
        VK_CHECK(vkCreateDescriptorSetLayout(device_, &layout_info, nullptr, &layout_));

        VkSamplerCreateInfo sampler_info{};
        sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sampler_info.magFilter = VK_FILTER_NEAREST;
        sampler_info.minFilter = VK_FILTER_NEAREST;
        sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler_info.maxLod = 0.0F;
        VK_CHECK(vkCreateSampler(device_, &sampler_info, nullptr, &sampler_));

        const VkDescriptorPoolSize pool_size{.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                             .descriptorCount = kPassInputBindingCount *
                                                                kMaxPassInputBindsPerFrame};
        VkDescriptorPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool_info.maxSets = kMaxPassInputBindsPerFrame;
        pool_info.poolSizeCount = 1;
        pool_info.pPoolSizes = &pool_size;
        for (FrameSets& frame : frames_) {
            VK_CHECK(vkCreateDescriptorPool(device_, &pool_info, nullptr, &frame.pool));
        }
    } catch (...) {
        destroy();
        throw;
    }
}

VulkanPassInputs::~VulkanPassInputs() {
    destroy();
}

void VulkanPassInputs::destroy() noexcept {
    for (FrameSets& frame : frames_) {
        if (frame.pool != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(device_, frame.pool, nullptr);
            frame.pool = VK_NULL_HANDLE;
        }
        frame.used = 0;
    }
    if (sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device_, sampler_, nullptr);
        sampler_ = VK_NULL_HANDLE;
    }
    if (layout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, layout_, nullptr);
        layout_ = VK_NULL_HANDLE;
    }
}

void VulkanPassInputs::begin_frame(std::uint32_t slot) {
    FrameSets& frame = frames_.at(slot);
    VK_CHECK(vkResetDescriptorPool(device_, frame.pool, 0));
    frame.used = 0;
}

void VulkanPassInputs::bind_in_frame(VkCommandBuffer cmd, VkPipelineLayout layout,
                                     std::uint32_t slot, const PassInputs& inputs,
                                     const VulkanResourceManager& resources) {
    FrameSets& frame = frames_.at(slot);
    if (frame.used >= kMaxPassInputBindsPerFrame) {
        throw std::runtime_error(
            "bind_pass_inputs: the frame already recorded kMaxPassInputBindsPerFrame binds");
    }
    const auto view_of = [&resources](ImageHandle image) {
        const VulkanImageRecord* record = resources.find_image(image);
        if (record == nullptr || record->view == VK_NULL_HANDLE) {
            throw std::invalid_argument(
                "VulkanPassInputs: an input is not live (the caller validates the inputs first)");
        }
        return record->view;
    };
    std::array<VkDescriptorImageInfo, kPassInputBindingCount> image_infos{};
    std::array<VkWriteDescriptorSet, kPassInputBindingCount> writes{};
    std::uint32_t write_count = 0;
    const auto add = [&](ImageHandle image, std::uint32_t binding) {
        if (!image.valid()) {
            return;
        }
        image_infos[write_count] = {.sampler = sampler_,
                                    .imageView = view_of(image),
                                    .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet& write = writes[write_count];
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstBinding = binding;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &image_infos[write_count];
        ++write_count;
    };
    add(inputs.color, kPassInputColorBinding);
    add(inputs.depth, kPassInputDepthBinding);

    VkDescriptorSetAllocateInfo set_info{};
    set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_info.descriptorPool = frame.pool;
    set_info.descriptorSetCount = 1;
    set_info.pSetLayouts = &layout_;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateDescriptorSets(device_, &set_info, &set));
    for (std::uint32_t i = 0; i < write_count; ++i) {
        writes[i].dstSet = set;
    }
    vkUpdateDescriptorSets(device_, write_count, writes.data(), 0, nullptr);
    ++frame.used;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, kPassInputDescriptorSet,
                            1, &set, 0, nullptr);
}

} // namespace aurore::rhi
