#pragma once

#include <aurore/rhi/device.hpp>

#include <memory>

#include "vulkan_barriers.hpp"
#include "vulkan_bind_groups.hpp"
#include "vulkan_bindless_table.hpp"
#include "vulkan_command_list.hpp"
#include "vulkan_common.hpp"
#include "vulkan_deletion_queue.hpp"
#include "vulkan_device_selection.hpp"
#include "vulkan_frame_commands.hpp"
#include "vulkan_frame_context.hpp"
#include "vulkan_instance.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_resources.hpp"
#include "vulkan_swapchain.hpp"
#include "vulkan_timings.hpp"
#include "vulkan_upload_service.hpp"

namespace aurore::rhi {

class VulkanDevice final : public Device {
public:
    explicit VulkanDevice(const DeviceDesc& desc);
    ~VulkanDevice() override;

    [[nodiscard]] const DeviceCapabilities& capabilities() const noexcept override {
        return device_info_.capabilities;
    }
    [[nodiscard]] std::uint32_t frames_in_flight() const noexcept override {
        return VulkanFrameContext::kMaxFramesInFlight;
    }
    [[nodiscard]] MemoryBudget memory_budget() const override;

    void wait_idle() override;
    [[nodiscard]] std::span<const GpuPassTiming> gpu_timings() override;
    void resize_swapchain(int width, int height) override;

    BufferHandle create_buffer(const BufferDesc& desc) override;
    void destroy_buffer(BufferHandle buffer) override;

    ImageHandle create_image(const ImageDesc& desc) override;
    [[nodiscard]] MemoryRequirements memory_requirements(const ImageDesc& desc) const override;
    [[nodiscard]] MemoryRequirements memory_requirements(const BufferDesc& desc) const override;
    MemoryHandle create_memory(const MemoryRequirements& requirements) override;
    void destroy_memory(MemoryHandle memory) override;
    ImageHandle create_placed_image(const ImageDesc& desc, MemoryHandle memory,
                                    std::uint64_t offset) override;
    BufferHandle create_placed_buffer(const BufferDesc& desc, MemoryHandle memory,
                                      std::uint64_t offset) override;
    void destroy_image(ImageHandle image) override;
    [[nodiscard]] std::optional<std::array<std::uint32_t, 2>>
    read_image_pixel_uint2_sync(ImageHandle image, std::uint32_t x, std::uint32_t y) override;
    [[nodiscard]] std::optional<std::vector<std::uint8_t>>
    read_image_rgba8_sync(ImageHandle image, std::uint32_t x, std::uint32_t y, std::uint32_t width,
                          std::uint32_t height) override;

    PipelineHandle create_graphics_pipeline(const GraphicsPipelineDesc& desc) override;
    PipelineHandle create_compute_pipeline(const ComputePipelineDesc& desc) override;
    void destroy_pipeline(PipelineHandle pipeline) override;

    void upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                            std::size_t size) override;

    Texture create_texture_from_file(const std::filesystem::path& path) override;
    Texture create_texture(const TextureDesc& desc, std::span<const std::byte> pixels) override;
    Texture begin_texture(const TextureDesc& desc) override;
    void upload_texture_rows(Texture texture, std::uint32_t first_row,
                             std::span<const std::byte> pixels) override;
    void destroy_texture(Texture texture) override;

    [[nodiscard]] std::uint32_t free_texture_slots() const noexcept override;

    [[nodiscard]] ImageHandle create_sampled_image(const SampledImageDesc& desc,
                                                   std::span<const std::byte> data) override;
    bool run_compute_job(const std::function<void(CommandList&)>& record) override;

    bool render_frame(const std::function<void(CommandList&)>& record_commands) override;

    [[nodiscard]] const VulkanDeviceInfo& info() const noexcept {
        return device_info_;
    }

    // Narrow accessors backing aurore::rhi::vulkan::native_handles()
    // (spec 0012-editor-shell) - not part of the abstract Device
    // interface, only meaningful to callers that already know they are
    // talking to the Vulkan backend specifically.
    [[nodiscard]] VkInstance instance_handle() const noexcept {
        return instance_.handle();
    }
    [[nodiscard]] VkFormat swapchain_color_format() const noexcept {
        return swapchain_->format();
    }
    [[nodiscard]] std::uint32_t swapchain_image_count() const noexcept {
        return swapchain_->image_count();
    }
    [[nodiscard]] VkImageView image_view_handle(ImageHandle image) const {
        return resources_->get_image_view(image);
    }

private:
    // Shared texture path of create_texture, begin_texture (no pixels) and
    // create_texture_from_file: checks for a bindless slot first (so exhaustion creates no image),
    // uploads, and writes the descriptor. Returns an
    // invalid Texture, with the error logged, on slot exhaustion or an image the backend refuses.
    Texture make_texture(const TextureDesc& desc, const void* pixels, std::size_t size);

    // Throws std::invalid_argument (one logged error) for a size push_constant_size_error refuses.
    void require_push_constant_size(std::uint32_t size) const;

    // The steps of render_frame after the fence reset. record_frame without a callback records the
    // minimal frame (the swapchain image's transitions only).
    void record_frame(std::uint32_t image_index,
                      const std::function<void(CommandList&)>& record_commands);
    void submit_frame(const FrameData& frame, std::uint32_t image_index);
    // VK_SUCCESS also for an out-of-date or suboptimal swapchain, recreated by the next frame.
    [[nodiscard]] VkResult present_frame(std::uint32_t image_index);
    // Submits and presents the minimal frame in place of one whose recording or submission threw.
    void recover_frame(const FrameData& frame, std::uint32_t image_index);

    // Runs `destroy_fn`, which destroys an image or buffer, once neither a frame in flight nor an
    // upload uses it.
    void defer_destruction(std::function<void()> destroy_fn);

    void ensure_readback(std::size_t bytes);
    void destroy_readback() noexcept;
    void readback_sync(VkImage image, ResourceState resting, std::uint32_t x, std::uint32_t y,
                       std::uint32_t width, std::uint32_t height, std::span<std::byte> destination);

    VulkanInstance instance_;
    VulkanDeviceInfo device_info_{};
    std::uint32_t budget_frame_ = 0;
    std::unique_ptr<VulkanSwapchain> swapchain_;
    std::unique_ptr<VulkanFrameContext> frame_context_;
    std::unique_ptr<VulkanFrameCommands> frame_commands_;
    std::unique_ptr<VulkanTimings> timings_;
    std::unique_ptr<VulkanResourceManager> resources_;
    // Every submission but the frames' (0044:T005). Uses resources_' allocator.
    std::unique_ptr<VulkanUploadService> uploads_;
    std::unique_ptr<VulkanBindlessTable> bindless_;
    std::unique_ptr<VulkanBindGroups> bind_groups_;
    std::unique_ptr<VulkanPipelineManager> pipelines_;
    VkBuffer readback_buffer_ = VK_NULL_HANDLE;
    VkDeviceSize readback_capacity_ = 0;
    VmaAllocation readback_allocation_ = VK_NULL_HANDLE;
    VmaAllocationInfo readback_allocation_info_{};
    bool recording_frame_ = false;
    // A lost device, or a failed frame that could not be replaced: render_frame only throws.
    bool device_lost_ = false;
    // True while run_compute_job's callback records: a job is not re-entrant and no frame may
    // start inside it.
    bool in_compute_job_ = false;
    // Declared last (after resources_/bindless_) so it is
    // destroyed FIRST during ~VulkanDevice() (reverse declaration
    // order). By the time member destruction runs, wait_idle() has
    // already been called (it flushes deletion_queue_ unconditionally,
    // see wait_idle()), so deletion_queue_ is empty here regardless —
    // this ordering is just defense-in-depth against use-after-free if
    // that invariant is ever broken.
    std::unique_ptr<DeferredDeletionQueue> deletion_queue_;
    bool swapchain_needs_recreation_ = false;
    int current_width_ = 0;
    int current_height_ = 0;
};

} // namespace aurore::rhi
