#include "vulkan_compute_job.hpp"

#include <array>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

#include "vulkan_barriers.hpp"
#include "vulkan_command_list.hpp"

namespace aurore::rhi {

namespace {

// Bindings of set kComputeJobDescriptorSet, in binding order (the contract of descriptor.hpp).
constexpr std::uint32_t kJobBindingCount = 6;
// Descriptors of each type one set holds: three samplers (array, cube, volume), two storage
// images (2D array, volume) and one storage buffer.
constexpr std::uint32_t kSamplersPerSet = 3;
constexpr std::uint32_t kStorageImagesPerSet = 2;
constexpr std::uint32_t kStorageBuffersPerSet = 1;

// Owns the transient sampled views of one blocking job, so a throwing `record` or a failed Vulkan
// call cannot leak them. The storage slots use the image's own per-mip views and need none.
class JobViews {
public:
    explicit JobViews(VkDevice device) : device_(device) {}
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
    [[nodiscard]] std::vector<VkImageView>& views() noexcept {
        return views_;
    }

private:
    VkDevice device_;
    std::vector<VkImageView> views_;
};

// A view of `mip_count` levels from `base_mip` over every layer of `record`'s image, appended to
// `views` (reserved first, so recording a created view cannot throw and leak it).
VkImageView create_view(VkDevice device, const VulkanImageRecord& record, VkImageViewType type,
                        std::uint32_t base_mip, std::uint32_t mip_count,
                        std::vector<VkImageView>& views) {
    views.reserve(views.size() + 1);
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
    VK_CHECK(vkCreateImageView(device, &info, nullptr, &view));
    views.push_back(view);
    return view;
}

} // namespace

const char* validate_compute_resources(const ComputeJobDesc& desc,
                                       const VulkanResourceManager& resources) {
    const auto image_info_of =
        [&resources](ImageHandle handle) -> std::optional<ComputeJobImageInfo> {
        const VulkanImageRecord* image = resources.find_image(handle);
        if (image == nullptr || image->mip_views.empty()) {
            return std::nullopt;
        }
        return ComputeJobImageInfo{.cube = image->cube,
                                   .usage = image->usage,
                                   .mip_levels = image->mip_levels,
                                   .array_layers = image->array_layers,
                                   .depth = image->depth};
    };
    const auto buffer_info_of =
        [&resources](BufferHandle handle) -> std::optional<ComputeJobBufferInfo> {
        const VulkanBufferRecord* buffer = resources.find_buffer(handle);
        if (buffer == nullptr) {
            return std::nullopt;
        }
        return ComputeJobBufferInfo{.size = buffer->size, .usage = buffer->usage};
    };
    return compute_job_desc_error(desc, image_info_of, buffer_info_of);
}

VulkanComputeJobs::VulkanComputeJobs(VkDevice device, std::uint32_t queue_family_index)
    : device_(device) {
    try {
        // Compute-stage only, PARTIALLY_BOUND (a job leaves unused slots unwritten). The binding
        // numbers are the contract of descriptor.hpp; a shader declares them in set 1.
        std::array<VkDescriptorSetLayoutBinding, kJobBindingCount> bindings{};
        bindings[0].binding = kComputeJobSampledArrayBinding;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[1].binding = kComputeJobSampledCubeBinding;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[2].binding = kComputeJobStorageBinding;
        bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        bindings[3].binding = kComputeJobSampledVolumeBinding;
        bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[4].binding = kComputeJobStorageVolumeBinding;
        bindings[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        bindings[5].binding = kComputeJobStorageBufferBinding;
        bindings[5].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        std::array<VkDescriptorBindingFlags, kJobBindingCount> flags{};
        for (std::uint32_t i = 0; i < kJobBindingCount; ++i) {
            bindings[i].descriptorCount = 1;
            bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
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

        pool_ = create_pool(1);
        for (FrameSets& frame : frames_) {
            frame.pool = create_pool(kMaxComputeBindsPerFrame);
            frame.views.reserve(static_cast<std::size_t>(kMaxComputeBindsPerFrame) * 2);
        }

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

VkDescriptorPool VulkanComputeJobs::create_pool(std::uint32_t max_sets) const {
    const std::array<VkDescriptorPoolSize, 3> pool_sizes{
        VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                             .descriptorCount = kSamplersPerSet * max_sets},
        VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                             .descriptorCount = kStorageImagesPerSet * max_sets},
        VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             .descriptorCount = kStorageBuffersPerSet * max_sets}};
    VkDescriptorPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.maxSets = max_sets;
    pool_info.poolSizeCount = static_cast<std::uint32_t>(pool_sizes.size());
    pool_info.pPoolSizes = pool_sizes.data();
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VK_CHECK(vkCreateDescriptorPool(device_, &pool_info, nullptr, &pool));
    return pool;
}

void VulkanComputeJobs::destroy_views(std::vector<VkImageView>& views) noexcept {
    for (const VkImageView view : views) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, view, nullptr);
        }
    }
    views.clear();
}

void VulkanComputeJobs::destroy() noexcept {
    for (FrameSets& frame : frames_) {
        destroy_views(frame.views);
        if (frame.pool != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(device_, frame.pool, nullptr);
            frame.pool = VK_NULL_HANDLE;
        }
        frame.used = 0;
    }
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

VkDescriptorSet VulkanComputeJobs::write_set(VkDescriptorPool pool, const ComputeJobDesc& desc,
                                             const VulkanResourceManager& resources,
                                             std::vector<VkImageView>& views) {
    const VkSampler sampler = resources.environment_sampler();
    // The vectors are sized up front: a write points into `image_infos` / `buffer_infos`.
    std::vector<VkDescriptorImageInfo> image_infos;
    std::vector<VkDescriptorBufferInfo> buffer_infos;
    std::vector<VkWriteDescriptorSet> writes;
    image_infos.reserve(kSamplersPerSet + kStorageImagesPerSet);
    buffer_infos.reserve(kStorageBuffersPerSet);
    writes.reserve(kJobBindingCount);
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
    const auto find = [&resources](ImageHandle image) -> const VulkanImageRecord& {
        const VulkanImageRecord* record = resources.find_image(image);
        if (record == nullptr || record->mip_views.empty()) {
            throw std::invalid_argument(
                "VulkanComputeJobs: an image is not a live sampled image (the caller validates a "
                "job before writing its set)");
        }
        return *record;
    };
    const auto add_sampled = [&](const ComputeJobSampledInput& input, VkImageViewType type,
                                 std::uint32_t binding) {
        if (!input.image.valid()) {
            return;
        }
        const VulkanImageRecord& record = find(input.image);
        // A 3D image has one level: its whole-image view is the sampled range already.
        const VkImageView view =
            type == VK_IMAGE_VIEW_TYPE_3D
                ? record.view
                : create_view(device_, record, type, input.base_mip, input.mip_count, views);
        add_write(binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                  {.sampler = sampler,
                   .imageView = view,
                   .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
    };
    const auto add_storage = [&](const ComputeJobStorageOutput& output, std::uint32_t binding) {
        if (!output.image.valid()) {
            return;
        }
        const VulkanImageRecord& record = find(output.image);
        add_write(binding, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                  {.sampler = VK_NULL_HANDLE,
                   .imageView = record.mip_views.at(output.mip),
                   .imageLayout = VK_IMAGE_LAYOUT_GENERAL});
    };

    add_sampled(desc.sampled_array, VK_IMAGE_VIEW_TYPE_2D_ARRAY, kComputeJobSampledArrayBinding);
    add_sampled(desc.sampled_cube, VK_IMAGE_VIEW_TYPE_CUBE, kComputeJobSampledCubeBinding);
    add_storage(desc.storage, kComputeJobStorageBinding);
    add_sampled(desc.sampled_volume, VK_IMAGE_VIEW_TYPE_3D, kComputeJobSampledVolumeBinding);
    add_storage(desc.storage_volume, kComputeJobStorageVolumeBinding);
    if (desc.storage_buffer.buffer.valid()) {
        const VulkanBufferRecord* buffer = resources.find_buffer(desc.storage_buffer.buffer);
        if (buffer == nullptr) {
            throw std::invalid_argument("VulkanComputeJobs: the storage buffer is not live");
        }
        buffer_infos.push_back(
            {.buffer = buffer->buffer,
             .offset = desc.storage_buffer.offset,
             .range = desc.storage_buffer.size == 0 ? VK_WHOLE_SIZE : desc.storage_buffer.size});
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstBinding = kComputeJobStorageBufferBinding;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = &buffer_infos.back();
        writes.push_back(write);
    }

    VkDescriptorSetAllocateInfo set_info{};
    set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_info.descriptorPool = pool;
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
    JobViews views(device_);
    // The previous job (and any record that threw) has finished with the pool: every job waits
    // for its fence before returning and a thrown record was never submitted.
    VK_CHECK(vkResetDescriptorPool(device_, pool_, 0));
    const VkDescriptorSet set = write_set(pool_, desc, resources, views.views());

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

    // 0035:T001: a storage-buffer output is released to every later reader (a frame's shaders, a
    // later job, a copy, a host map) by the job itself; submission order on the one queue carries
    // the barrier to the later submissions, and the fence wait below covers the host.
    if (desc.storage_buffer.buffer.valid()) {
        VkMemoryBarrier2 release{};
        release.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        release.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        release.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
        release.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_2_HOST_BIT;
        release.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT |
                                VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_HOST_READ_BIT;
        cmd_pipeline_barrier2(command_buffer_, {}, {}, {&release, 1});
    }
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

void VulkanComputeJobs::begin_frame(std::uint32_t slot) {
    FrameSets& frame = frames_.at(slot);
    destroy_views(frame.views);
    VK_CHECK(vkResetDescriptorPool(device_, frame.pool, 0));
    frame.used = 0;
}

void VulkanComputeJobs::bind_in_frame(VkCommandBuffer cmd, VkPipelineLayout layout,
                                      std::uint32_t slot, const ComputeJobDesc& desc,
                                      const VulkanResourceManager& resources) {
    FrameSets& frame = frames_.at(slot);
    if (frame.used >= kMaxComputeBindsPerFrame) {
        throw std::runtime_error(
            "bind_compute_resources: the frame already recorded kMaxComputeBindsPerFrame binds");
    }
    const VkDescriptorSet set = write_set(frame.pool, desc, resources, frame.views);
    ++frame.used;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, kComputeJobDescriptorSet,
                            1, &set, 0, nullptr);
}

} // namespace aurore::rhi
