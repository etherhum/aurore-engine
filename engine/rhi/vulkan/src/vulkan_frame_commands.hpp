#pragma once

#include <aurore/rhi/command_list.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "vulkan_common.hpp"
#include "vulkan_device_selection.hpp"
#include "vulkan_frame_context.hpp"

namespace aurore::rhi {

// The command buffers of one frame on the graphics queue and, where the device has one, on the
// async compute queue (ADR-0044 Decision 1, 0045:T005b). A queue's work is cut into submissions
// where another queue waits for it or it waits for another queue, and each submission signals the
// next value of its queue's timeline semaphore.
//
// The first compute submission of a frame waits for the graphics work of the frames before and for
// the uploads. The device lets the last graphics one wait for all compute work, so the frame's
// fence covers both queues.
class VulkanFrameCommands {
public:
    explicit VulkanFrameCommands(const VulkanDeviceInfo& info);
    ~VulkanFrameCommands();
    VulkanFrameCommands(const VulkanFrameCommands&) = delete;
    VulkanFrameCommands& operator=(const VulkanFrameCommands&) = delete;
    VulkanFrameCommands(VulkanFrameCommands&&) = delete;
    VulkanFrameCommands& operator=(VulkanFrameCommands&&) = delete;

    // Starts recording with the command buffers of a frame slot whose fence has signalled. Drops a
    // frame that was recorded and never submitted.
    void begin_frame(std::uint32_t slot);

    // The open command buffer of a queue, begun on first use.
    [[nodiscard]] VkCommandBuffer commands(QueueType queue);

    // `recorded` tells whether the open command buffer holds work another queue may depend on;
    // it is closed then.
    [[nodiscard]] QueuePoint signal(QueueType queue, bool recorded);
    // Returns true when it closed the open command buffer.
    bool wait(QueueType queue, QueuePoint point, bool recorded);

    struct FrameSync {
        VkSemaphore image_available = VK_NULL_HANDLE;
        VkSemaphore render_finished = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        VkSemaphore uploads = VK_NULL_HANDLE; // a timeline, with the value to wait for
        std::uint64_t upload_value = 0;
    };
    // Submits the frame in recording order, with the open graphics commands last. Throws
    // DeviceLostError when only a part of it was accepted: nothing would signal the rest.
    void submit(const FrameSync& sync);

private:
    struct Submission {
        QueueType queue = QueueType::Graphics;
        VkCommandBuffer commands = VK_NULL_HANDLE;
        std::uint64_t wait_value = 0; // of the other queue's timeline; 0 waits for nothing
        std::uint64_t signal_value = 0;
    };
    struct Slot {
        VkCommandPool pool = VK_NULL_HANDLE;
        std::vector<VkCommandBuffer> buffers;
        std::size_t used = 0;
    };
    struct Queue {
        VkQueue handle = VK_NULL_HANDLE;
        VkSemaphore timeline = VK_NULL_HANDLE;
        std::array<Slot, VulkanFrameContext::kMaxFramesInFlight> slots{};
        std::uint64_t submitted = 0; // the last value a submission signals
        std::uint64_t recorded = 0;  // the same, with the submissions being recorded
        std::uint64_t waited = 0;    // of the other queue
        Submission open{};
    };

    [[nodiscard]] Queue& at(QueueType queue) noexcept {
        return queues_[static_cast<std::size_t>(queue)];
    }
    void close(QueueType type);
    void destroy() noexcept;

    VkDevice device_;
    std::array<Queue, 2> queues_{};
    std::uint32_t slot_ = 0;
    std::vector<Submission> closed_;
};

} // namespace aurore::rhi
