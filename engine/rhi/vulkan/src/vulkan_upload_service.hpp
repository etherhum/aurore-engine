#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_set>
#include <vector>
#include <vk_mem_alloc.h>

#include "vulkan_common.hpp"
#include "vulkan_staging_ring.hpp"

namespace aurore::rhi {

// Whether a device-local buffer should live in host-visible memory so that its first upload is a
// plain memory write: true when the largest device-local heap has a host-visible type (unified
// memory, resizable BAR). The small BAR window of other discrete GPUs does not qualify.
[[nodiscard]] bool
supports_in_place_uploads(const VkPhysicalDeviceMemoryProperties& memory) noexcept;

// Every submission outside the frame's own (ADR-0043 Decision 6, 0044:T005): batched uploads,
// blocking compute jobs and readbacks, on the graphics queue, with one timeline semaphore.
//
// An upload copies its bytes into a staging ring and records its GPU copy into the pending batch.
// The batch is submitted before the next submission of any kind (flush() by the frame,
// submit_and_wait() by a job or readback), or earlier when the ring is full, so everything
// submitted after the upload call sees the data. Each submission signals the next timeline value;
// its staging space and command buffers are reused once that value has passed.
//
// A batch starts and ends with a full memory barrier: its copies run after all earlier GPU work
// and before all later work, whatever that work reads or writes.
//
// Not thread-safe: render thread only, like every other device call.
class VulkanUploadService {
public:
    static constexpr VkDeviceSize kRingBytes = 32ULL * 1024 * 1024;

    VulkanUploadService(VkDevice device, VkQueue queue, std::uint32_t queue_family_index,
                        VmaAllocator allocator, VkDeviceSize copy_alignment,
                        VkDeviceSize ring_bytes = kRingBytes);
    // Waits for this service's submissions. A batch never flushed is dropped.
    ~VulkanUploadService();

    VulkanUploadService(const VulkanUploadService&) = delete;
    VulkanUploadService& operator=(const VulkanUploadService&) = delete;
    VulkanUploadService(VulkanUploadService&&) = delete;
    VulkanUploadService& operator=(VulkanUploadService&&) = delete;

    // Bytes in staging memory and the pending batch that must read them.
    struct Staged {
        VkCommandBuffer commands = VK_NULL_HANDLE;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceSize offset = 0;
    };

    // Copies `size` (> 0) bytes to staging memory. The caller records its copy into
    // Staged::commands at once: the next call to this service may submit them. A size beyond the
    // ring gets a buffer of its own, one at a time. May block until the GPU releases space.
    [[nodiscard]] Staged stage(const void* data, std::size_t size);

    // Stages `size` (> 0) bytes and records their copy to `offset` of `destination`. Copies to the
    // same buffer apply in call order.
    void upload_buffer(VkBuffer destination, VkDeviceSize offset, const void* data,
                       std::size_t size);

    // Submits the pending batch, if any. When the submission fails the batch stays pending and goes
    // first in the next one (a lost device accepts none).
    void flush();

    // Records commands with `record`, submits them after the pending batch and waits for both.
    // An exception of `record` propagates with nothing submitted.
    void submit_and_wait(const std::function<void(VkCommandBuffer)>& record);

    // The value that has passed once the GPU has finished with every upload recorded and every
    // submission made through this service so far.
    [[nodiscard]] std::uint64_t pending_value() const noexcept {
        return batch_ != kNoCommands || !ended_.empty() ? submitted_ + 1 : submitted_;
    }
    // For a wait of another queue: the timeline and the last value a submission signals.
    [[nodiscard]] VkSemaphore timeline() const noexcept {
        return timeline_;
    }
    [[nodiscard]] std::uint64_t submitted_value() const noexcept {
        return submitted_;
    }
    // The last value the GPU has passed.
    [[nodiscard]] std::uint64_t completed_value();

    // Counts every queue submission, this service's and the frames' (note_frame_submission()). A
    // buffer created since the last one is unknown to the GPU and may be written in place.
    [[nodiscard]] std::uint64_t submission_count() const noexcept {
        return submission_count_;
    }
    void note_frame_submission() noexcept {
        ++submission_count_;
    }

private:
    static constexpr std::size_t kNoCommands = static_cast<std::size_t>(-1);

    struct Commands {
        VkCommandBuffer buffer = VK_NULL_HANDLE;
        // The value that frees the buffer for reuse; kRecording until it is submitted.
        std::uint64_t value = 0;
    };
    static constexpr std::uint64_t kRecording = static_cast<std::uint64_t>(-1);

    struct StagingBuffer {
        VkBuffer buffer = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        void* mapped = nullptr;
    };

    void destroy() noexcept;
    [[nodiscard]] StagingBuffer create_staging_buffer(VkDeviceSize size) const;
    void destroy_large() noexcept;

    // Index into commands_ of a command buffer in the recording state.
    [[nodiscard]] std::size_t begin_commands();
    void begin_batch();
    // Ends the pending batch, if any, and appends it to ended_.
    void end_batch();
    // Submits ended_, then `job` unless it is kNoCommands, with the next timeline value.
    void submit(std::size_t job);
    void wait(std::uint64_t value);
    void reclaim(std::uint64_t completed) noexcept;

    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    VkDeviceSize copy_alignment_ = 1;
    VkCommandPool command_pool_ = VK_NULL_HANDLE;
    VkSemaphore timeline_ = VK_NULL_HANDLE;
    std::uint64_t submitted_ = 0; // the last value a submission signals
    std::uint64_t completed_ = 0; // the last value seen passed
    std::uint64_t submission_count_ = 0;

    std::vector<Commands> commands_;
    std::size_t batch_ = kNoCommands;
    // Batches ready to submit, in order: empty between calls unless a submission failed.
    std::vector<std::size_t> ended_;
    // The buffers the pending batch already copies to: a second copy needs a barrier.
    std::unordered_set<VkBuffer> batch_destinations_;

    StagingRing ring_;
    StagingBuffer ring_buffer_{};
    StagingBuffer large_{}; // an upload beyond the ring, until large_value_ passes
    std::uint64_t large_value_ = 0;
};

} // namespace aurore::rhi
