#include "vulkan_upload_service.hpp"

#include <algorithm>
#include <cstring>
#include <exception>
#include <limits>
#include <optional>
#include <utility>

#include "vulkan_barriers.hpp"

namespace aurore::rhi {

namespace {

// The least common multiple of every texel size a copy uses (4 and 8 bytes) with room to spare.
constexpr VkDeviceSize kMinCopyAlignment = 16;

constexpr VkAccessFlags2 kAllAccess = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
constexpr VkAccessFlags2 kCopyAccess =
    VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT;

void full_barrier(VkCommandBuffer commands, VkPipelineStageFlags2 source_stage,
                  VkPipelineStageFlags2 destination_stage, VkAccessFlags2 destination_access) {
    VkMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    barrier.srcStageMask = source_stage;
    barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    barrier.dstStageMask = destination_stage;
    barrier.dstAccessMask = destination_access;
    cmd_pipeline_barrier2(commands, {}, {}, {&barrier, 1});
}

} // namespace

bool supports_in_place_uploads(const VkPhysicalDeviceMemoryProperties& memory) noexcept {
    VkDeviceSize largest = 0;
    for (std::uint32_t i = 0; i < memory.memoryHeapCount; ++i) {
        if ((memory.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0) {
            largest = std::max(largest, memory.memoryHeaps[i].size);
        }
    }
    constexpr VkMemoryPropertyFlags kShared =
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    for (std::uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
        const VkMemoryType& type = memory.memoryTypes[i];
        if ((type.propertyFlags & kShared) == kShared &&
            memory.memoryHeaps[type.heapIndex].size == largest) {
            return true;
        }
    }
    return false;
}

VulkanUploadService::VulkanUploadService(VkDevice device, VkQueue queue,
                                         std::uint32_t queue_family_index, VmaAllocator allocator,
                                         VkDeviceSize copy_alignment, VkDeviceSize ring_bytes)
    : device_(device), queue_(queue), allocator_(allocator),
      copy_alignment_(std::max(copy_alignment, kMinCopyAlignment)), ring_(ring_bytes) {
    try {
        VkCommandPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool_info.flags =
            VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool_info.queueFamilyIndex = queue_family_index;
        VK_CHECK(vkCreateCommandPool(device_, &pool_info, nullptr, &command_pool_));

        VkSemaphoreTypeCreateInfo type_info{};
        type_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
        type_info.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        VkSemaphoreCreateInfo semaphore_info{};
        semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        semaphore_info.pNext = &type_info;
        VK_CHECK(vkCreateSemaphore(device_, &semaphore_info, nullptr, &timeline_));

        ring_buffer_ = create_staging_buffer(ring_bytes);
    } catch (...) {
        destroy();
        throw;
    }
}

VulkanUploadService::~VulkanUploadService() {
    // Nothing to recover from here: a lost device has no work in flight either.
    VkSemaphoreWaitInfo wait_info{};
    wait_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    wait_info.semaphoreCount = 1;
    wait_info.pSemaphores = &timeline_;
    wait_info.pValues = &submitted_;
    vkWaitSemaphores(device_, &wait_info, std::numeric_limits<std::uint64_t>::max());
    destroy();
}

void VulkanUploadService::destroy() noexcept {
    destroy_large();
    if (ring_buffer_.buffer != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, ring_buffer_.buffer, ring_buffer_.allocation);
        ring_buffer_ = {};
    }
    if (timeline_ != VK_NULL_HANDLE) {
        vkDestroySemaphore(device_, timeline_, nullptr);
        timeline_ = VK_NULL_HANDLE;
    }
    if (command_pool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, command_pool_, nullptr);
        command_pool_ = VK_NULL_HANDLE;
    }
}

VulkanUploadService::StagingBuffer
VulkanUploadService::create_staging_buffer(VkDeviceSize size) const {
    VkBufferCreateInfo buffer_info{};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = size;
    buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo allocation_info{};
    allocation_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
    allocation_info.flags =
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    StagingBuffer staging{};
    VmaAllocationInfo result{};
    VK_CHECK(vmaCreateBuffer(allocator_, &buffer_info, &allocation_info, &staging.buffer,
                             &staging.allocation, &result));
    staging.mapped = result.pMappedData;
    return staging;
}

void VulkanUploadService::destroy_large() noexcept {
    if (large_.buffer != VK_NULL_HANDLE) {
        vmaDestroyBuffer(allocator_, large_.buffer, large_.allocation);
        large_ = {};
    }
}

VulkanUploadService::Staged VulkanUploadService::stage(const void* data, std::size_t size) {
    if (size > ring_.capacity()) {
        if (large_.buffer != VK_NULL_HANDLE) {
            flush();
            // Never submitted when its batch was dropped (end_batch).
            if (large_value_ <= submitted_) {
                wait(large_value_);
            }
            destroy_large();
        }
        begin_batch();
        large_ = create_staging_buffer(size);
        large_value_ = submitted_ + 1; // the batch's
        std::memcpy(large_.mapped, data, size);
        VK_CHECK(vmaFlushAllocation(allocator_, large_.allocation, 0, VK_WHOLE_SIZE));
        return {.commands = commands_[batch_].buffer, .buffer = large_.buffer, .offset = 0};
    }

    begin_batch();
    std::optional<std::uint64_t> offset = ring_.allocate(size, copy_alignment_);
    while (!offset.has_value()) {
        if (ring_.has_pending()) {
            flush();
        }
        // A ring without space and without pending ranges holds a submitted one.
        wait(ring_.oldest_value().value());
        begin_batch();
        offset = ring_.allocate(size, copy_alignment_);
    }
    std::memcpy(static_cast<std::byte*>(ring_buffer_.mapped) + *offset, data, size);
    VK_CHECK(vmaFlushAllocation(allocator_, ring_buffer_.allocation, *offset, size));
    return {.commands = commands_[batch_].buffer, .buffer = ring_buffer_.buffer, .offset = *offset};
}

void VulkanUploadService::upload_buffer(VkBuffer destination, VkDeviceSize offset, const void* data,
                                        std::size_t size) {
    const Staged staged = stage(data, size);
    if (!batch_destinations_.insert(destination).second) {
        full_barrier(staged.commands, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                     VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    }
    const VkBufferCopy region{.srcOffset = staged.offset, .dstOffset = offset, .size = size};
    vkCmdCopyBuffer(staged.commands, staged.buffer, destination, 1, &region);
}

void VulkanUploadService::flush() {
    end_batch();
    if (!ended_.empty()) {
        submit(kNoCommands);
    }
}

void VulkanUploadService::submit_and_wait(const std::function<void(VkCommandBuffer)>& record) {
    const std::size_t job = begin_commands();
    std::exception_ptr failure; // rethrown after the handler, not inside it (TD-0005)
    try {
        record(commands_[job].buffer);
        VK_CHECK(vkEndCommandBuffer(commands_[job].buffer));
        // `record` may have staged uploads too: they come first, as for a frame.
        end_batch();
        submit(job);
    } catch (...) {
        failure = std::current_exception();
    }
    if (failure) {
        commands_[job].value = 0;
        std::rethrow_exception(failure);
    }
    wait(submitted_);
}

std::uint64_t VulkanUploadService::completed_value() {
    std::uint64_t value = 0;
    VK_CHECK(vkGetSemaphoreCounterValue(device_, timeline_, &value));
    reclaim(value);
    return completed_;
}

std::size_t VulkanUploadService::begin_commands() {
    const std::uint64_t completed = completed_value();
    const auto free = std::ranges::find_if(
        commands_, [completed](const Commands& entry) { return entry.value <= completed; });
    const auto index = static_cast<std::size_t>(free - commands_.begin());
    if (free == commands_.end()) {
        VkCommandBufferAllocateInfo allocate_info{};
        allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocate_info.commandPool = command_pool_;
        allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate_info.commandBufferCount = 1;
        VkCommandBuffer buffer = VK_NULL_HANDLE;
        VK_CHECK(vkAllocateCommandBuffers(device_, &allocate_info, &buffer));
        commands_.push_back({.buffer = buffer}); // the pool owns it either way
    } else {
        // An abandoned recording is not reset by vkBeginCommandBuffer.
        VK_CHECK(vkResetCommandBuffer(free->buffer, 0));
    }
    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(commands_[index].buffer, &begin_info));
    commands_[index].value = kRecording;
    return index;
}

void VulkanUploadService::begin_batch() {
    if (batch_ != kNoCommands) {
        return;
    }
    batch_ = begin_commands();
    full_barrier(commands_[batch_].buffer, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                 VK_PIPELINE_STAGE_2_TRANSFER_BIT, kCopyAccess);
}

void VulkanUploadService::end_batch() {
    if (batch_ == kNoCommands) {
        return;
    }
    ended_.reserve(ended_.size() + 1);
    const std::size_t batch = std::exchange(batch_, kNoCommands);
    batch_destinations_.clear();
    const VkCommandBuffer commands = commands_[batch].buffer;
    full_barrier(commands, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                 VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, kAllAccess);
    if (const VkResult result = vkEndCommandBuffer(commands); result != VK_SUCCESS) {
        // Vulkan leaves nothing to retry with.
        commands_[batch].value = 0;
        AURORE_LOG_ERROR("RHI", "Recording the pending uploads failed: they were dropped.");
        VK_CHECK(result);
    }
    ended_.push_back(batch);
}

void VulkanUploadService::submit(std::size_t job) {
    std::vector<std::size_t> indices = ended_;
    if (job != kNoCommands) {
        indices.push_back(job);
    }
    std::vector<VkCommandBufferSubmitInfo> command_infos;
    command_infos.reserve(indices.size());
    for (const std::size_t index : indices) {
        VkCommandBufferSubmitInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
        info.commandBuffer = commands_[index].buffer;
        command_infos.push_back(info);
    }
    VkSemaphoreSubmitInfo signal_info{};
    signal_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    signal_info.semaphore = timeline_;
    signal_info.value = submitted_ + 1;
    signal_info.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkSubmitInfo2 submit_info{};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit_info.commandBufferInfoCount = static_cast<std::uint32_t>(command_infos.size());
    submit_info.pCommandBufferInfos = command_infos.data();
    submit_info.signalSemaphoreInfoCount = 1;
    submit_info.pSignalSemaphoreInfos = &signal_info;
    VK_CHECK(vkQueueSubmit2(queue_, 1, &submit_info, VK_NULL_HANDLE)); // ended_ stays on a failure
    ended_.clear();
    ++submitted_;
    ++submission_count_;
    for (const std::size_t index : indices) {
        commands_[index].value = submitted_;
    }
    ring_.submitted(submitted_);
}

void VulkanUploadService::wait(std::uint64_t value) {
    VkSemaphoreWaitInfo wait_info{};
    wait_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    wait_info.semaphoreCount = 1;
    wait_info.pSemaphores = &timeline_;
    wait_info.pValues = &value;
    VK_CHECK(vkWaitSemaphores(device_, &wait_info, std::numeric_limits<std::uint64_t>::max()));
    reclaim(value);
}

void VulkanUploadService::reclaim(std::uint64_t completed) noexcept {
    completed_ = std::max(completed_, completed);
    ring_.release(completed_);
    if (large_value_ <= completed_) {
        destroy_large();
    }
}

} // namespace aurore::rhi
