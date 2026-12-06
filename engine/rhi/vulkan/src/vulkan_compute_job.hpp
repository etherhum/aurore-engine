#pragma once

#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/descriptor.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

#include "vulkan_frame_context.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_resources.hpp"

namespace aurore::rhi {

// compute_job_desc_error against the live resources of `resources`: only an image made by
// create_sampled_image (it alone has the per-mip views) and a live buffer are describable. Shared
// by Device::run_compute_job and CommandList::bind_compute_resources.
[[nodiscard]] const char* validate_compute_resources(const ComputeJobDesc& desc,
                                                     const VulkanResourceManager& resources);

// The backend of Device::run_compute_job (ADR-0023 section 4, 0024:T001a) and of the in-frame
// CommandList::bind_compute_resources (ADR-0033 section 2, 0035:T001): the descriptor set layout
// of set kComputeJobDescriptorSet, the private objects (a descriptor pool of one set, a command
// pool with its one command buffer, a fence) that one blocking job at a time uses, and one
// descriptor pool per frame in flight for the in-frame binds.
//
// The set is separate from the update-after-bind set 0 on purpose: a storage-image binding there
// would need the descriptorBindingStorageImageUpdateAfterBind device feature, which the device
// selection neither requires nor enables. A set is allocated fresh (from a reset pool), written
// once before recording and never updated afterwards, so it needs no flags beyond
// PARTIALLY_BOUND, which lets a job leave the slots it does not use unwritten.
//
// Not thread-safe and not re-entrant: like texture uploads, a job runs to completion on the
// render thread, which is what makes the single pool, command buffer and fence sufficient. The
// frame pools follow the frame slots: begin_frame(slot) is called once the slot's in-flight fence
// was waited, which is when the slot's previous sets and transient views are no longer in use.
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
    // `record` with a command list over the job's command buffer, appends the storage-buffer
    // release barrier when `desc` names a buffer, submits it on `queue` and waits for the private
    // fence. The transient views of the sampled slots are destroyed on every path; a Vulkan
    // failure throws std::runtime_error (VK_CHECK) and an exception of `record` propagates, in
    // both cases with nothing left submitted and no object leaked.
    void run(const ComputeJobDesc& desc, VulkanResourceManager& resources,
             VulkanPipelineManager& pipelines, VkQueue queue,
             const std::function<void(CommandList&)>& record);

    // Frame slot `slot` begins (its in-flight fence was waited): its previous in-frame sets and
    // transient views are released.
    void begin_frame(std::uint32_t slot);

    // Allocates a set from frame slot `slot`'s pool, writes `desc` (already validated) into it and
    // binds it at set kComputeJobDescriptorSet of `layout` on `cmd`. Throws std::runtime_error when
    // the slot already holds kMaxComputeBindsPerFrame sets; nothing is recorded then.
    void bind_in_frame(VkCommandBuffer cmd, VkPipelineLayout layout, std::uint32_t slot,
                       const ComputeJobDesc& desc, const VulkanResourceManager& resources);

private:
    struct FrameSets {
        VkDescriptorPool pool = VK_NULL_HANDLE;
        std::uint32_t used = 0;
        std::vector<VkImageView> views;
    };

    void destroy() noexcept;
    void destroy_views(std::vector<VkImageView>& views) noexcept;
    [[nodiscard]] VkDescriptorPool create_pool(std::uint32_t max_sets) const;
    // Allocates one set of `pool` and writes the slots `desc` names; the transient sampled views
    // are appended to `views`, which the caller keeps until the GPU finished with the set.
    [[nodiscard]] VkDescriptorSet write_set(VkDescriptorPool pool, const ComputeJobDesc& desc,
                                            const VulkanResourceManager& resources,
                                            std::vector<VkImageView>& views);

    VkDevice device_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkCommandPool command_pool_ = VK_NULL_HANDLE;
    VkCommandBuffer command_buffer_ = VK_NULL_HANDLE;
    VkFence fence_ = VK_NULL_HANDLE;
    std::array<FrameSets, VulkanFrameContext::kMaxFramesInFlight> frames_{};
};

} // namespace aurore::rhi
