#pragma once

// The Vulkan backend's device, resources and upload service without a window, for the hidden
// "[gpu]" cases of its private upload service (KI-0001: CI has no Vulkan device). The cases of the
// public RHI use gpu_bench.hpp.

#include <aurore/rhi/device.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <vector>

#include "../engine/rhi/vulkan/src/vulkan_barriers.hpp"
#include "../engine/rhi/vulkan/src/vulkan_device_selection.hpp"
#include "../engine/rhi/vulkan/src/vulkan_instance.hpp"
#include "../engine/rhi/vulkan/src/vulkan_resources.hpp"
#include "../engine/rhi/vulkan/src/vulkan_upload_service.hpp"
#include "log_capture.hpp"

namespace aurore::test {

using Bytes = std::vector<std::byte>;

// The backend objects the service needs, without a window, and a ring small enough to wrap often.
class UploadBench {
public:
    static constexpr VkDeviceSize kRingBytes = 64ULL * 1024;

    UploadBench()
        : instance_(true),
          info_(rhi::VulkanDeviceSelection::create_device(instance_.handle(), VK_NULL_HANDLE)),
          resources_(std::make_unique<rhi::VulkanResourceManager>(
              instance_.handle(), info_.physical_device, info_.device, 0.0F, false)),
          uploads_(std::make_unique<rhi::VulkanUploadService>(
              info_.device, info_.graphics_queue, info_.queue_family_index, resources_->allocator(),
              1, kRingBytes)) {}
    UploadBench(const UploadBench&) = delete;
    UploadBench& operator=(const UploadBench&) = delete;
    ~UploadBench() {
        uploads_.reset();
        resources_.reset();
        vkDestroyDevice(info_.device, nullptr);
    }

    rhi::VulkanUploadService& uploads() {
        return *uploads_;
    }
    rhi::VulkanResourceManager& resources() {
        return *resources_;
    }

    rhi::BufferHandle create_buffer(std::size_t size) {
        return resources_->create_buffer(
            {.size = size, .usage = rhi::BufferUsage::TransferDst | rhi::BufferUsage::TransferSrc},
            uploads_->submission_count());
    }
    void upload(rhi::BufferHandle buffer, std::size_t offset, std::span<const std::byte> data) {
        resources_->upload_buffer_data(buffer, offset, data.data(), data.size(), *uploads_);
    }

    // Copies the first `size` bytes of `buffer` out of the GPU.
    Bytes read_buffer(rhi::BufferHandle buffer, std::size_t size) {
        const rhi::BufferHandle host =
            resources_->create_buffer({.size = size,
                                       .usage = rhi::BufferUsage::TransferDst,
                                       .memory = rhi::MemoryUsage::GpuToCpu},
                                      uploads_->submission_count());
        const rhi::VulkanBufferRecord target = *resources_->find_buffer(host);
        uploads_->submit_and_wait([&](VkCommandBuffer commands) {
            const VkBufferCopy region{.srcOffset = 0, .dstOffset = 0, .size = size};
            vkCmdCopyBuffer(commands, resources_->get_buffer(buffer), target.buffer, 1, &region);
            VkMemoryBarrier2 to_host{};
            to_host.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
            to_host.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            to_host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
            to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
            rhi::cmd_pipeline_barrier2(commands, {}, {}, {&to_host, 1});
        });
        vmaInvalidateAllocation(resources_->allocator(), target.allocation, 0, VK_WHOLE_SIZE);
        Bytes bytes(size);
        std::memcpy(bytes.data(), target.allocation_info.pMappedData, size);
        resources_->destroy_buffer(host);
        return bytes;
    }

private:
    rhi::VulkanInstance instance_;
    rhi::VulkanDeviceInfo info_;
    std::unique_ptr<rhi::VulkanResourceManager> resources_;
    std::unique_ptr<rhi::VulkanUploadService> uploads_;
};

inline void check_clean(const LogCapture& validation, const LogCapture& rhi_log) {
    CHECK(rhi_log.count("validation=true") == 1);
    CHECK(validation.count("[error]") == 0);
    CHECK(validation.count("[warning]") == 0);
}

} // namespace aurore::test
