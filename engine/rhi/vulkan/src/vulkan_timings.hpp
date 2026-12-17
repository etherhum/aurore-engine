#pragma once

#include <aurore/rhi/device.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "vulkan_device_selection.hpp"
#include "vulkan_frame_context.hpp"

namespace aurore::rhi {

// Each pool belongs to one frame slot and is reset only after its fence signals.
class VulkanTimings {
public:
    VulkanTimings(VkInstance instance, const VulkanDeviceInfo& info);
    ~VulkanTimings();
    VulkanTimings(const VulkanTimings&) = delete;
    VulkanTimings& operator=(const VulkanTimings&) = delete;
    VulkanTimings(VulkanTimings&&) = delete;
    VulkanTimings& operator=(VulkanTimings&&) = delete;

    void begin_frame(VkCommandBuffer cmd, std::uint32_t slot);
    void begin_label(VkCommandBuffer cmd, std::string_view name);
    void end_label(VkCommandBuffer cmd) noexcept;
    void submitted(VkFence fence) noexcept;
    void retire(std::uint32_t slot);
    [[nodiscard]] std::span<const GpuPassTiming> poll();

private:
    static constexpr std::uint32_t kMaxRanges = 64;
    struct Slot {
        VkQueryPool pool = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        std::uint64_t serial = 0;
        std::vector<GpuPassTiming> ranges;
    };
    void collect(Slot& slot);

    VkDevice device_;
    std::uint32_t valid_bits_;
    double period_ns_;
    PFN_vkCmdBeginDebugUtilsLabelEXT begin_debug_;
    PFN_vkCmdEndDebugUtilsLabelEXT end_debug_;
    std::array<Slot, VulkanFrameContext::kMaxFramesInFlight> slots_{};
    Slot* current_ = nullptr;
    std::array<std::uint32_t, kMaxRanges> stack_{};
    std::uint32_t depth_ = 0;
    std::uint32_t skipped_ = 0;
    std::uint64_t submitted_serial_ = 0;
    std::uint64_t completed_serial_ = 0;
    std::vector<GpuPassTiming> completed_;
};

} // namespace aurore::rhi
