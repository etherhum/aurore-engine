#include "vulkan_compute_job.hpp"

#include <array>
#include <limits>
#include <stdexcept>
#include <vector>

#include "vulkan_command_list.hpp"

namespace aurore::rhi {

// Owns the transient sampled views of one job, so a throwing `record` or a failed Vulkan call
// cannot leak them. The storage slot uses the image's own per-mip view and needs none.
class JobViews {
public:
    // Reserved up front so that recording a created view cannot throw (and leak it).
    explicit JobViews(VkDevice device) : device_(device) {
        views_.reserve(2);
    }
    JobViews(const JobViews&) = delete;
    JobViews& operator=(const JobViews&) = delete;
    JobViews(JobViews&&) = delete;
    JobViews& operator=(JobViews&&) = delete;
    ~JobViews() {
        for (const VkImageView view : views_) {
            if (view != VK_NULL_HANDLE) {
                vkDestroyImageView(device_, view, nullptr);
            }
        }
    }

    // A view of `mip_count` levels from `base_mip` over every layer of `record`'s image.
    [[nodiscard]] VkImageView create(const VulkanImageRecord& record, VkImageViewType type,
                                     std::uint32_t base_mip, std::uint32_t mip_count) {
        VkImageViewCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        info.image = record.image;
        info.viewType = type;
        info.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        info.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                                 .baseMipLevel = base_mip,
                                 .levelCount = mip_count,
                                 .baseArrayLayer = 0,
                                 .layerCount = record.array_layers};
        VkImageView view = VK_NULL_HANDLE;
        VK_CHECK(vkCreateImageView(device_, &info, nullptr, &view));
        views_.push_back(view);
        return view;
    }

private:
    VkDevice device_;
    std::vector<VkImageView> views_;
};

VulkanComputeJobs::VulkanComputeJobs(VkDevice device, std::uint32_t queue_family_index)
    : device_(device) {
    try {
        // Compute-stage only, PARTIALLY_BOUND (a job leaves unused slots unwritten). The binding
        // numbers are the contract of descriptor.hpp; a shader declares them in set 1.
        std::array<VkDescriptorSetLayoutBinding, 3> bindings{};
        bindings[0].binding = kComputeJobSampledArrayBinding;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[1].binding = kComputeJobSampledCubeBinding;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[2].binding = kComputeJobStorageBinding;
        bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        for (VkDescriptorSetLayoutBinding& binding : bindings) {
            binding.descriptorCount = 1;
            binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        const std::array<VkDescriptorBindingFlags, 3> flags{
            VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT, VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT,
            VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT};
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

        const std::array<VkDescriptorPoolSize, 2> pool_sizes{
            VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                 .descriptorCount = 2},
            VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, .descriptorCount = 1}};
        VkDescriptorPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool_info.maxSets = 1;
        pool_info.poolSizeCount = static_cast<std::uint32_t>(pool_sizes.size());
        pool_info.pPoolSizes = pool_sizes.data();
        VK_CHECK(vkCreateDescriptorPool(device_, &pool_info, nullptr, &pool_));

        VkCommandPoolCreateInfo command_pool_info{};
        command_pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        command_pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        command_pool_info.queueFamilyIndex = queue_family_index;
        VK_CHECK(vkCreateCommandPool(device_, &command_pool_info, nullptr, &command_pool_));

        VkCommandBufferAllocateInfo allocate_info{};
        allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocate_info.commandPool = command_pool_;
        allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate_info.commandBufferCount = 1;
        VK_CHECK(vkAllocateCommandBuffers(device_, &allocate_info, &command_buffer_));

        VkFenceCreateInfo fence_info{};
        fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VK_CHECK(vkCreateFence(device_, &fence_info, nullptr, &fence_));
    } catch (...) {
        destroy();
        throw;
    }
}

VulkanComputeJobs::~VulkanComputeJobs() {
    destroy();
}

void VulkanComputeJobs::destroy() noexcept {
    if (fence_ != VK_NULL_HANDLE) {
        vkDestroyFence(device_, fence_, nullptr);
        fence_ = VK_NULL_HANDLE;
    }
    if (command_pool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, command_pool_, nullptr);
        command_pool_ = VK_NULL_HANDLE;
        command_buffer_ = VK_NULL_HANDLE;
    }
    if (pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, pool_, nullptr);
        pool_ = VK_NULL_HANDLE;
    }
    if (layout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, layout_, nullptr);
        layout_ = VK_NULL_HANDLE;
    }
}

VkDescriptorSet VulkanComputeJobs::write_job_set(const ComputeJobDesc& desc,
                                                 const VulkanResourceManager& resources,
                                                 const VulkanImageRecord& storage,
                                                 JobViews& views) {
    const VkSampler sampler = resources.environment_sampler();
    // Both vectors are sized up front: a write points into `image_infos`.
    std::vector<VkDescriptorImageInfo> image_infos;
    std::vector<VkWriteDescriptorSet> writes;
    image_infos.reserve(3);
    writes.reserve(3);
    const auto add_write = [&](std::uint32_t binding, VkDescriptorType type,
                               const VkDescriptorImageInfo& info) {
        image_infos.push_back(info);
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstBinding = binding;
        write.descriptorCount = 1;
        write.descriptorType = type;
        write.pImageInfo = &image_infos.back();
        writes.push_back(write);
    };
    const auto add_sampled = [&](const ComputeJobSampledInput& input, VkImageViewType type,
                                 std::uint32_t binding) {
        if (!input.image.valid()) {
            return;
        }
        const VulkanImageRecord* record = resources.find_image(input.image);
        if (record == nullptr) {
            throw std::invalid_argument("VulkanComputeJobs::run: a sampled input is not live");
        }
        const VkImageView view = views.create(*record, type, input.base_mip, input.mip_count);
        add_write(binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                  {.sampler = sampler,
                   .imageView = view,
                   .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
    };

    add_sampled(desc.sampled_array, VK_IMAGE_VIEW_TYPE_2D_ARRAY, kComputeJobSampledArrayBinding);
    add_sampled(desc.sampled_cube, VK_IMAGE_VIEW_TYPE_CUBE, kComputeJobSampledCubeBinding);
    add_write(kComputeJobStorageBinding, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
              {.sampler = VK_NULL_HANDLE,
               .imageView = storage.mip_views.at(desc.storage.mip),
               .imageLayout = VK_IMAGE_LAYOUT_GENERAL});

    // The previous job (and any record that threw) has finished with the pool: every job waits
    // for its fence before returning and a thrown record was never submitted.
    VK_CHECK(vkResetDescriptorPool(device_, pool_, 0));
    VkDescriptorSetAllocateInfo set_info{};
    set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_info.descriptorPool = pool_;
    set_info.descriptorSetCount = 1;
    set_info.pSetLayouts = &layout_;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateDescriptorSets(device_, &set_info, &set));
    for (VkWriteDescriptorSet& write : writes) {
        write.dstSet = set;
    }
    vkUpdateDescriptorSets(device_, static_cast<std::uint32_t>(writes.size()), writes.data(), 0,
                           nullptr);
    return set;
}

void VulkanComputeJobs::run(const ComputeJobDesc& desc, VulkanResourceManager& resources,
                            VulkanPipelineManager& pipelines, VkQueue queue,
                            const std::function<void(CommandList&)>& record) {
    const VulkanImageRecord* storage = resources.find_image(desc.storage.image);
    if (storage == nullptr || storage->mip_views.size() <= desc.storage.mip) {
        throw std::invalid_argument("VulkanComputeJobs::run: the storage output is not a live "
                                    "sampled image (the device validates a job before running it)");
    }

    JobViews views(device_);
    const VkDescriptorSet set = write_job_set(desc, resources, *storage, views);

    VK_CHECK(vkResetCommandPool(device_, command_pool_, 0));
    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(command_buffer_, &begin_info));

    // A job sees only the job set: there is no swapchain here and set 0 is not bound.
    VulkanCommandList commands(command_buffer_, VK_NULL_HANDLE, VK_NULL_HANDLE,
                               VkExtent2D{.width = 0, .height = 0}, resources, pipelines,
                               VK_NULL_HANDLE, set);
    record(commands);
    VK_CHECK(vkEndCommandBuffer(command_buffer_));

    VkSubmitInfo submit_info{};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &command_buffer_;
    VK_CHECK(vkQueueSubmit(queue, 1, &submit_info, fence_));
    VK_CHECK(
        vkWaitForFences(device_, 1, &fence_, VK_TRUE, std::numeric_limits<std::uint64_t>::max()));
    VK_CHECK(vkResetFences(device_, 1, &fence_));
}

} // namespace aurore::rhi
