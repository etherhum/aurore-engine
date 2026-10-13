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

    void wait_and_reset_in_flight_fence();

private:
    VkDevice device_ = VK_NULL_HANDLE;
    std::array<FrameData, kMaxFramesInFlight> frames_{};
    uint32_t current_frame_index_ = 0;
};

} // namespace aurore::rhi
