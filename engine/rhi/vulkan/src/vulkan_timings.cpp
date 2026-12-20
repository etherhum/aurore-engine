#include "vulkan_timings.hpp"

#include "vulkan_timestamp_math.hpp"

namespace aurore::rhi {

VulkanTimings::VulkanTimings(VkInstance instance, const VulkanDeviceInfo& info)
    : device_(info.device), valid_bits_(info.timestamp_valid_bits),
      period_ns_(info.properties.limits.timestampPeriod),
      begin_debug_(reinterpret_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(
          vkGetInstanceProcAddr(instance, "vkCmdBeginDebugUtilsLabelEXT"))),
      end_debug_(reinterpret_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(
          vkGetInstanceProcAddr(instance, "vkCmdEndDebugUtilsLabelEXT"))) {}

VulkanTimings::~VulkanTimings() {
    // The device waits for idle before releasing frame resources.
    for (const auto& slot : slots_) {
        if (slot.pool != VK_NULL_HANDLE) {
            vkDestroyQueryPool(device_, slot.pool, nullptr);
        }
    }
}

void VulkanTimings::begin_frame(std::uint32_t slot) {
    current_ = &slots_[slot];
    current_->ranges.clear();
    depth_ = 0;
    skipped_ = 0;
    if (valid_bits_ == 0) {
        return;
    }
    constexpr std::uint32_t count = 2 * kMaxRanges;
    if (current_->pool == VK_NULL_HANDLE) {
        VkQueryPoolCreateInfo desc{};
        desc.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        desc.queryType = VK_QUERY_TYPE_TIMESTAMP;
        desc.queryCount = count;
        VK_CHECK(vkCreateQueryPool(device_, &desc, nullptr, &current_->pool));
    }
    vkResetQueryPool(device_, current_->pool, 0, count); // the slot's fence has signalled
}

void VulkanTimings::begin_label(VkCommandBuffer cmd, std::string_view name) {
    auto& ranges = current_->ranges;
    if (ranges.size() >= kMaxRanges) {
        ++skipped_;
        return;
    }
    const auto index = static_cast<std::uint32_t>(ranges.size());
    ranges.push_back({std::string(name), std::nullopt});
    stack_[depth_++] = index;
    if (begin_debug_ && end_debug_) {
        VkDebugUtilsLabelEXT label{};
        label.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
        label.pLabelName = ranges.back().name.c_str();
        begin_debug_(cmd, &label);
    }
    if (current_->pool != VK_NULL_HANDLE) {
        vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, current_->pool, 2 * index);
    }
}

void VulkanTimings::end_label(VkCommandBuffer cmd) noexcept {
    if (skipped_ != 0) {
        --skipped_;
        return;
    }
    if (depth_ == 0) {
        return;
    }
    const auto index = stack_[--depth_];
    if (current_->pool != VK_NULL_HANDLE) {
        vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, current_->pool,
                             2 * index + 1);
    }
    if (begin_debug_ && end_debug_) {
        end_debug_(cmd);
    }
}

void VulkanTimings::submitted(VkFence fence) noexcept {
    current_->fence = fence;
    current_->serial = ++submitted_serial_;
    current_ = nullptr;
}

void VulkanTimings::collect(Slot& slot) {
    if (slot.serial <= completed_serial_) {
        return;
    }
    if (slot.pool != VK_NULL_HANDLE && !slot.ranges.empty()) {
        std::array<std::uint64_t, 2 * kMaxRanges> ticks{};
        const auto count = static_cast<std::uint32_t>(slot.ranges.size()) * 2;
        const auto result =
            vkGetQueryPoolResults(device_, slot.pool, 0, count, sizeof(ticks), ticks.data(),
                                  sizeof(ticks[0]), VK_QUERY_RESULT_64_BIT);
        if (result != VK_NOT_READY) {
            VK_CHECK(result);
            for (std::size_t i = 0; i < slot.ranges.size(); ++i) {
                slot.ranges[i].milliseconds =
                    timestamp_milliseconds(ticks[2 * i], ticks[2 * i + 1], valid_bits_, period_ns_);
            }
        }
    }
    completed_serial_ = slot.serial;
    completed_.swap(slot.ranges);
}

void VulkanTimings::retire(std::uint32_t slot) {
    collect(slots_[slot]);
    slots_[slot].fence = VK_NULL_HANDLE;
}

std::span<const GpuPassTiming> VulkanTimings::poll() {
    // Query availability alone can belong to the previous use of a pool if the
    // GPU has not reached its recorded reset. Only trust a completed submission.
    Slot* latest = nullptr;
    for (auto& slot : slots_) {
        if (slot.fence == VK_NULL_HANDLE || slot.serial <= completed_serial_ ||
            (latest && slot.serial <= latest->serial)) {
            continue;
        }
        const auto status = vkGetFenceStatus(device_, slot.fence);
        if (status != VK_NOT_READY) {
            VK_CHECK(status);
            latest = &slot;
        }
    }
    if (latest) {
        collect(*latest);
    }
    return completed_;
}

} // namespace aurore::rhi
