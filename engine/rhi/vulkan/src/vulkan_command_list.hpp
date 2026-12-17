#pragma once

#include <aurore/rhi/command_list.hpp>

#include "vulkan_common.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_resources.hpp"

namespace aurore::rhi {

class VulkanComputeJobs;
class VulkanPassInputs;
class VulkanTimings;

class VulkanCommandList final : public CommandList {
public:
    // `compute_job_set` is the set kComputeJobDescriptorSet that bind_pipeline binds for a
    // compute pipeline; it is null outside Device::run_compute_job (a frame binds set 0 only).
    // `frame_compute` and `frame_slot` serve bind_compute_resources inside a frame (0035:T001);
    // without them (a job, or a list that is not a frame's) bind_compute_resources throws.
    // rame_pass_inputs serves bind_pass_inputs the same way (0036:T001).
    VulkanCommandList(VkCommandBuffer cmd, VkImage swapchain_image,
                      VkImageView swapchain_image_view, VkExtent2D extent,
                      VulkanResourceManager& resources, VulkanPipelineManager& pipelines,
                      VkDescriptorSet bindless_set = VK_NULL_HANDLE,
                      VkDescriptorSet compute_job_set = VK_NULL_HANDLE,
                      VulkanComputeJobs* frame_compute = nullptr, std::uint32_t frame_slot = 0,
                      VulkanPassInputs* frame_pass_inputs = nullptr,
                      VulkanTimings* timings = nullptr);
    ~VulkanCommandList() override = default;

    void begin_label(std::string_view name) override;
    void end_label() noexcept override;
    void transition_swapchain_image(SwapchainImageBarrier barrier) override;
    void begin_rendering(const float clear_color[4], ImageHandle depth_image = ImageHandle{},
                         float clear_depth = 1.0F) override;
    void begin_shadow_rendering(ImageHandle depth_array_image, std::uint32_t layer,
                                std::uint32_t resolution, float clear_depth = 1.0F) override;
    void begin_offscreen_rendering(const OffscreenRenderingDesc& desc) override;
    void end_rendering() override;

    void bind_pipeline(PipelineHandle pipeline) override;
    void bind_vertex_buffer(BufferHandle buffer) override;
    void bind_vertex_buffers(std::uint32_t first_binding, std::span<const BufferHandle> buffers,
                             std::span<const std::uint64_t> offsets) override;
    void bind_index_buffer(BufferHandle buffer) override;
    void draw(std::uint32_t vertex_count) override;
    void draw_indexed(std::uint32_t index_count, std::uint32_t first_index = 0,
                      std::uint32_t instance_count = 1, std::uint32_t first_instance = 0) override;
    void draw_indexed_indirect(BufferHandle buffer, std::uint64_t offset, std::uint32_t draw_count,
                               std::uint32_t stride) override;

    void push_constants(PipelineHandle pipeline, const void* data, std::uint32_t size) override;
    void transition_image(ImageHandle image, ResourceState before, ResourceState after) override;
    void transition_image(ImageHandle image, const ImageSubresourceRange& range,
                          ResourceState before, ResourceState after) override;
    void dispatch(std::uint32_t group_count_x, std::uint32_t group_count_y,
                  std::uint32_t group_count_z) override;
    void bind_compute_resources(PipelineHandle compute_pipeline,
                                const ComputeJobDesc& resources) override;
    void bind_pass_inputs(PipelineHandle graphics_pipeline, const PassInputs& inputs) override;
    void memory_barrier(ResourceState before, ResourceState after) override;

    // Narrow accessor backing aurore::rhi::vulkan::command_buffer_handle()
    // (spec 0012-editor-shell) - not part of the abstract CommandList
    // interface.
    [[nodiscard]] VkCommandBuffer native_handle() const noexcept {
        return cmd_;
    }

private:
    // A command list of Device::run_compute_job has no swapchain or render pass: frame and
    // graphics commands throw std::logic_error there instead of recording invalid commands.
    void reject_in_compute_job(const char* command) const;
    VkCommandBuffer cmd_ = VK_NULL_HANDLE;
    VkImage swapchain_image_ = VK_NULL_HANDLE;
    VkImageView swapchain_image_view_ = VK_NULL_HANDLE;
    VkExtent2D extent_{};
    VulkanResourceManager& resources_;
    VulkanPipelineManager& pipelines_;
    VkDescriptorSet bindless_set_ = VK_NULL_HANDLE;
    VkDescriptorSet compute_job_set_ = VK_NULL_HANDLE;
    VulkanComputeJobs* frame_compute_ = nullptr;
    std::uint32_t frame_slot_ = 0;
    VulkanPassInputs* frame_pass_inputs_ = nullptr;
    VulkanTimings* timings_ = nullptr;
};

} // namespace aurore::rhi
