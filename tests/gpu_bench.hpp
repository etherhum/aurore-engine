#pragma once

// The Vulkan backend's device, resources and upload service without a window, for the hidden
// "[gpu]" tests (KI-0001: CI has no Vulkan device).

#include <aurore/rhi/device.hpp>

#include <algorithm>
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
    [[nodiscard]] VkDevice device() const {
        return info_.device;
    }

    rhi::BufferHandle create_buffer(std::size_t size) {
        return resources_->create_buffer(
            {.size = size, .usage = rhi::BufferUsage::TransferDst | rhi::BufferUsage::TransferSrc},
            uploads_->submission_count());
    }
    void upload(rhi::BufferHandle buffer, std::size_t offset, std::span<const std::byte> data) {
        resources_->upload_buffer_data(buffer, offset, data.data(), data.size(), *uploads_);
    }

    // Copies `size` bytes out of the GPU with `record(commands, destination)`.
    template <typename Record> Bytes read(std::size_t size, const Record& record) {
        const rhi::BufferHandle host =
            resources_->create_buffer({.size = size,
                                       .usage = rhi::BufferUsage::TransferDst,
                                       .memory = rhi::MemoryUsage::GpuToCpu},
                                      uploads_->submission_count());
        const rhi::VulkanBufferRecord target = *resources_->find_buffer(host);
        uploads_->submit_and_wait([&](VkCommandBuffer commands) {
            record(commands, target.buffer);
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
    Bytes read_buffer(rhi::BufferHandle buffer, std::size_t size) {
        return read(size, [&](VkCommandBuffer commands, VkBuffer destination) {
            const VkBufferCopy region{.srcOffset = 0, .dstOffset = 0, .size = size};
            vkCmdCopyBuffer(commands, resources_->get_buffer(buffer), destination, 1, &region);
        });
    }
    // Every level and layer, tightly packed, mip-major then layer-major. Returns the image to
    // ShaderReadOnly.
    Bytes read_image(rhi::ImageHandle handle, std::uint32_t texel_bytes) {
        const rhi::VulkanImageRecord image = *resources_->find_image(handle);
        std::vector<VkBufferImageCopy> regions;
        VkDeviceSize size = 0;
        for (std::uint32_t level = 0; level < image.mip_levels; ++level) {
            for (std::uint32_t layer = 0; layer < image.array_layers; ++layer) {
                VkBufferImageCopy region{};
                region.bufferOffset = size;
                region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, layer, 1};
                region.imageExtent = {std::max(1U, image.width >> level),
                                      std::max(1U, image.height >> level), 1};
                size += static_cast<VkDeviceSize>(region.imageExtent.width) *
                        region.imageExtent.height * texel_bytes;
                regions.push_back(region);
            }
        }
        return read(size, [&](VkCommandBuffer commands, VkBuffer destination) {
            const auto transition = [&](rhi::ResourceState before, rhi::ResourceState after) {
                const VkImageMemoryBarrier2 barrier =
                    rhi::make_image_barrier(image.image, before, after, VK_IMAGE_ASPECT_COLOR_BIT,
                                            0, image.mip_levels, 0, image.array_layers);
                rhi::cmd_pipeline_barrier2(commands, {&barrier, 1});
            };
            transition(rhi::ResourceState::ShaderReadOnly, rhi::ResourceState::TransferSrc);
            vkCmdCopyImageToBuffer(commands, image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   destination, static_cast<std::uint32_t>(regions.size()),
                                   regions.data());
            transition(rhi::ResourceState::TransferSrc, rhi::ResourceState::ShaderReadOnly);
        });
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
