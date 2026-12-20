#include "vulkan_frame_context.hpp"

#include <limits>

namespace aurore::rhi {

VulkanFrameContext::VulkanFrameContext(VkDevice device) : device_(device) {
    VkFenceCreateInfo fence_info{};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    VkSemaphoreCreateInfo semaphore_info{};
    semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
        auto& frame = frames_[i];
        VK_CHECK(vkCreateFence(device_, &fence_info, nullptr, &frame.in_flight_fence));
        VK_CHECK(
            vkCreateSemaphore(device_, &semaphore_info, nullptr, &frame.image_available_semaphore));
    }

    AURORE_LOG_INFO("RHI", "Vulkan frame context initialized ({} frames in flight).",
                    kMaxFramesInFlight);
}

VulkanFrameContext::~VulkanFrameContext() {
    if (device_ == VK_NULL_HANDLE) {
        return;
    }

    for (auto& frame : frames_) {
        if (frame.in_flight_fence != VK_NULL_HANDLE) {
            vkDestroyFence(device_, frame.in_flight_fence, nullptr);
            frame.in_flight_fence = VK_NULL_HANDLE;
        }
        if (frame.image_available_semaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, frame.image_available_semaphore, nullptr);
            frame.image_available_semaphore = VK_NULL_HANDLE;
        }
    }
}

VulkanFrameContext::VulkanFrameContext(VulkanFrameContext&& other) noexcept
    : device_(other.device_), frames_(other.frames_),
      current_frame_index_(other.current_frame_index_) {
    other.device_ = VK_NULL_HANDLE;
    for (auto& f : other.frames_) {
        f = {};
    }
}

VulkanFrameContext& VulkanFrameContext::operator=(VulkanFrameContext&& other) noexcept {
    if (this != &other) {
        this->~VulkanFrameContext();
        device_ = other.device_;
        frames_ = other.frames_;
        current_frame_index_ = other.current_frame_index_;
        other.device_ = VK_NULL_HANDLE;
        for (auto& f : other.frames_) {
            f = {};
        }
    }
    return *this;
}

void VulkanFrameContext::wait_for_in_flight_fence() {
    auto& frame = frames_[current_frame_index_];
    VK_CHECK(vkWaitForFences(device_, 1, &frame.in_flight_fence, VK_TRUE,
                             std::numeric_limits<uint64_t>::max()));
}

void VulkanFrameContext::reset_in_flight_fence() {
    auto& frame = frames_[current_frame_index_];
    VK_CHECK(vkResetFences(device_, 1, &frame.in_flight_fence));
}

} // namespace aurore::rhi
