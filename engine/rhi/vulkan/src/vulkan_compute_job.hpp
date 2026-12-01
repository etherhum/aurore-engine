#pragma once

#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/descriptor.hpp>

#include <cstdint>
#include <functional>

#include "vulkan_pipeline.hpp"
#include "vulkan_resources.hpp"

namespace aurore::rhi {

class JobViews;

// The backend of Device::run_compute_job (ADR-0023 section 4, 0024:T001a): the descriptor set
// layout of set kComputeJobDescriptorSet, and the private objects (a descriptor pool of one set,
// a command pool with its one command buffer, a fence) that one blocking job at a time uses.
//
// The set is separate from the update-after-bind set 0 on purpose: a storage-image binding there
// would need the descriptorBindingStorageImageUpdateAfterBind device feature, which the device
// selection neither requires nor enables. A job's set is allocated fresh (the pool is reset
// first), written once before recording and never updated afterwards, so it needs no flags
// beyond PARTIALLY_BOUND, which lets a job leave the slots it does not use unwritten.
//
// Not thread-safe and not re-entrant: like texture uploads, a job runs to completion on the
// render thread, which is what makes the single pool, command buffer and fence sufficient.
class VulkanComputeJobs {
public:
    VulkanComputeJobs(VkDevice device, std::uint32_t queue_family_index);
    ~VulkanComputeJobs();

    VulkanComputeJobs(const VulkanComputeJobs&) = delete;
    VulkanComputeJobs& operator=(const VulkanComputeJobs&) = delete;
    VulkanComputeJobs(VulkanComputeJobs&&) = delete;
    VulkanComputeJobs& operator=(VulkanComputeJobs&&) = delete;

    // The layout every compute pipeline layout carries at set kComputeJobDescriptorSet.
    [[nodiscard]] VkDescriptorSetLayout layout() const noexcept {
        return layout_;
    }

    // Writes the set for `desc` (already validated against compute_job_desc_error and live), calls
    // `record` with a command list over the job's command buffer, submits it on `queue` and waits
    // for the private fence. The transient views of the sampled slots are destroyed on every
    // path; a Vulkan failure throws std::runtime_error (VK_CHECK) and an exception of `record`
    // propagates, in both cases with nothing left submitted and no object leaked.
    void run(const ComputeJobDesc& desc, VulkanResourceManager& resources,
             VulkanPipelineManager& pipelines, VkQueue queue,
             const std::function<void(CommandList&)>& record);

private:
    void destroy() noexcept;
    // Allocates the job's set (resetting the pool) and writes the slots `desc` names; the
    // transient sampled views live in `views`, which the caller keeps until the job finished.
    [[nodiscard]] VkDescriptorSet write_job_set(const ComputeJobDesc& desc,
                                                const VulkanResourceManager& resources,
                                                const VulkanImageRecord& storage, JobViews& views);

    VkDevice device_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkCommandPool command_pool_ = VK_NULL_HANDLE;
    VkCommandBuffer command_buffer_ = VK_NULL_HANDLE;
    VkFence fence_ = VK_NULL_HANDLE;
};

} // namespace aurore::rhi
