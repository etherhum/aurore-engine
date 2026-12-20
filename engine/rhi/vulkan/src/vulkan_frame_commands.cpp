#include "vulkan_frame_commands.hpp"

#include <algorithm>

namespace aurore::rhi {

namespace {

[[nodiscard]] VkSemaphoreSubmitInfo semaphore_info(VkSemaphore semaphore, std::uint64_t value,
                                                   VkPipelineStageFlags2 stages) noexcept {
    VkSemaphoreSubmitInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    info.semaphore = semaphore;
    info.value = value;
    info.stageMask = stages;
    return info;
}

[[nodiscard]] constexpr QueueType other(QueueType queue) noexcept {
    return queue == QueueType::Graphics ? QueueType::AsyncCompute : QueueType::Graphics;
}

} // namespace

VulkanFrameCommands::VulkanFrameCommands(const VulkanDeviceInfo& info) : device_(info.device) {
    const auto create = [this](Queue& queue, VkQueue handle, std::uint32_t family) {
        queue.handle = handle;
        VkCommandPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool_info.queueFamilyIndex = family;
        for (Slot& slot : queue.slots) {
            VK_CHECK(vkCreateCommandPool(device_, &pool_info, nullptr, &slot.pool));
        }
        VkSemaphoreTypeCreateInfo type_info{};
        type_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
        type_info.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        VkSemaphoreCreateInfo timeline_info{};
        timeline_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        timeline_info.pNext = &type_info;
        VK_CHECK(vkCreateSemaphore(device_, &timeline_info, nullptr, &queue.timeline));
    };
    try {
        create(at(QueueType::Graphics), info.graphics_queue, info.queue_family_index);
        if (info.compute_queue != VK_NULL_HANDLE) {
            create(at(QueueType::AsyncCompute), info.compute_queue, info.compute_family_index);
        }
    } catch (...) {
        destroy();
        throw;
    }
}

VulkanFrameCommands::~VulkanFrameCommands() {
    destroy(); // the device is idle
}

void VulkanFrameCommands::destroy() noexcept {
    for (Queue& queue : queues_) {
        for (Slot& slot : queue.slots) {
            if (slot.pool != VK_NULL_HANDLE) {
                vkDestroyCommandPool(device_, slot.pool, nullptr);
            }
        }
        if (queue.timeline != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, queue.timeline, nullptr);
        }
    }
}

void VulkanFrameCommands::begin_frame(std::uint32_t slot) {
    slot_ = slot;
    closed_.clear();
    for (Queue& queue : queues_) {
        if (queue.handle != VK_NULL_HANDLE) {
            VK_CHECK(vkResetCommandPool(device_, queue.slots[slot].pool, 0));
        }
        queue.slots[slot].used = 0;
        queue.recorded = queue.submitted;
        queue.open = {};
    }
    // The graphics work of earlier frames may still read what this frame's compute work writes;
    // their last graphics submission waited for all their compute work.
    Queue& graphics = at(QueueType::Graphics);
    Queue& compute = at(QueueType::AsyncCompute);
    compute.open.wait_value = graphics.submitted;
    compute.waited = graphics.submitted;
    graphics.waited = compute.submitted;
}

VkCommandBuffer VulkanFrameCommands::commands(QueueType type) {
    Queue& queue = at(type);
    if (queue.open.commands != VK_NULL_HANDLE) {
        return queue.open.commands;
    }
    Slot& slot = queue.slots[slot_];
    if (slot.used == slot.buffers.size()) {
        VkCommandBufferAllocateInfo allocate_info{};
        allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocate_info.commandPool = slot.pool;
        allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate_info.commandBufferCount = 1;
        VkCommandBuffer buffer = VK_NULL_HANDLE;
        VK_CHECK(vkAllocateCommandBuffers(device_, &allocate_info, &buffer));
        slot.buffers.push_back(buffer);
    }
    const VkCommandBuffer buffer = slot.buffers[slot.used++];
    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(buffer, &begin_info));
    queue.open.queue = type;
    queue.open.commands = buffer;
    return buffer;
}

void VulkanFrameCommands::close(QueueType type) {
    Queue& queue = at(type);
    VK_CHECK(vkEndCommandBuffer(commands(type)));
    queue.open.signal_value = ++queue.recorded;
    closed_.push_back(queue.open);
    queue.open = {};
}

QueuePoint VulkanFrameCommands::signal(QueueType queue, bool recorded) {
    if (recorded) {
        close(queue);
    }
    return {.queue = queue, .value = at(queue).recorded};
}

bool VulkanFrameCommands::wait(QueueType queue, QueuePoint point, bool recorded) {
    Queue& waiting = at(queue);
    if (point.queue == queue || point.value <= waiting.waited) {
        return false;
    }
    if (recorded) {
        close(queue);
    }
    waiting.open.wait_value = std::max(waiting.open.wait_value, point.value);
    waiting.waited = point.value;
    return recorded;
}

void VulkanFrameCommands::submit(const FrameSync& sync) {
    close(QueueType::Graphics);
    bool first_graphics = true;
    bool first_compute = true;
    for (std::size_t i = 0; i < closed_.size(); ++i) {
        const Submission& submission = closed_[i];
        const bool graphics = submission.queue == QueueType::Graphics;
        const bool last = i + 1 == closed_.size(); // the graphics commands closed above
        std::array<VkSemaphoreSubmitInfo, 2> waits{};
        std::uint32_t wait_count = 0;
        if (submission.wait_value != 0) {
            waits[wait_count++] =
                semaphore_info(at(other(submission.queue)).timeline, submission.wait_value,
                               VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
        }
        if (graphics && first_graphics) {
            waits[wait_count++] = semaphore_info(sync.image_available, 0,
                                                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
            first_graphics = false;
        } else if (!graphics && first_compute) {
            // The barrier that ends an upload batch only covers the graphics queue.
            if (sync.upload_value != 0) {
                waits[wait_count++] = semaphore_info(sync.uploads, sync.upload_value,
                                                     VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
            }
            first_compute = false;
        }
        Queue& queue = at(submission.queue);
        const std::array signals{
            semaphore_info(queue.timeline, submission.signal_value,
                           VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT),
            semaphore_info(sync.render_finished, 0, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT)};

        VkCommandBufferSubmitInfo commands{};
        commands.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
        commands.commandBuffer = submission.commands;
        VkSubmitInfo2 submit_info{};
        submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
        submit_info.waitSemaphoreInfoCount = wait_count;
        submit_info.pWaitSemaphoreInfos = waits.data();
        submit_info.commandBufferInfoCount = 1;
        submit_info.pCommandBufferInfos = &commands;
        submit_info.signalSemaphoreInfoCount = last ? 2 : 1;
        submit_info.pSignalSemaphoreInfos = signals.data();
        const VkResult result =
            vkQueueSubmit2(queue.handle, 1, &submit_info, last ? sync.fence : VK_NULL_HANDLE);
        if (result != VK_SUCCESS && i > 0) {
            throw DeviceLostError("a frame was only partly submitted");
        }
        VK_CHECK(result);
        queue.submitted = submission.signal_value;
    }
    closed_.clear();
}

} // namespace aurore::rhi
