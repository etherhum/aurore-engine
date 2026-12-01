#pragma once

#include <array>
#include <cstdint>

#include "vulkan_common.hpp"

namespace aurore::rhi {

struct FrameData {
    VkCommandPool command_pool = VK_NULL_HANDLE;
    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    VkFence in_flight_fence = VK_NULL_HANDLE;
    VkSemaphore image_available_semaphore = VK_NULL_HANDLE;
};

class VulkanFrameContext {
public:
    static constexpr uint32_t kMaxFramesInFlight = 2;

    VulkanFrameContext(VkDevice device, uint32_t queue_family_index);
    ~VulkanFrameContext();

    VulkanFrameContext(const VulkanFrameContext&) = delete;
    VulkanFrameContext& operator=(const VulkanFrameContext&) = delete;
    VulkanFrameContext(VulkanFrameContext&& other) noexcept;
    VulkanFrameContext& operator=(VulkanFrameContext&& other) noexcept;

    [[nodiscard]] FrameData& current_frame() noexcept {
        return frames_[current_frame_index_];
    }
    [[nodiscard]] const FrameData& current_frame() const noexcept {
        return frames_[current_frame_index_];
    }
    [[nodiscard]] uint32_t current_frame_index() const noexcept {
        return current_frame_index_;
    }

    void advance_frame() noexcept {
        current_frame_index_ = (current_frame_index_ + 1) % kMaxFramesInFlight;
    }

    // Wait for this slot's previous submission. The fence is reset only once the frame is
    // certain to be submitted (after a successful acquire), so an out-of-date acquire
    // cannot leave an unsignaled, never-submitted fence behind.
    void wait_for_in_flight_fence();
    void reset_in_flight_fence();

    // Waits for every slot's previous submission, i.e. for all frames in flight (0024:T001: a
    // descriptor that a pending frame may read is rewritten only after this). A slot whose fence
    // was never reset is already signalled.
    void wait_for_all_in_flight_fences();

private:
    VkDevice device_ = VK_NULL_HANDLE;
    std::array<FrameData, kMaxFramesInFlight> frames_{};
    uint32_t current_frame_index_ = 0;
};

} // namespace aurore::rhi
