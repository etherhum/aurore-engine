#pragma once

#include <aurore/rhi/command_list.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>

#include "vulkan_common.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_resources.hpp"

namespace aurore::rhi {

class VulkanBindGroups;
class VulkanFrameCommands;
class VulkanPassInputs;
class VulkanTimings;

class VulkanCommandList final : public CommandList {
public:
    // A list with the arena VulkanBindGroups::kJobArena records a compute job: no swapchain. Any
    // other arena is the frame slot's.
    struct Sets {
        VulkanBindGroups& groups;
        std::size_t arena;
        VkDescriptorSet bindless = VK_NULL_HANDLE;
    };

    VulkanCommandList(VkCommandBuffer cmd, VkImage swapchain_image,
                      VkImageView swapchain_image_view, VkExtent2D extent,
                      VulkanResourceManager& resources, VulkanPipelineManager& pipelines,
                      const Sets& sets, VulkanTimings* timings = nullptr);
    // A list of a frame: the graphics one, or the one its async_compute() returns.
    struct Frame {
        VulkanFrameCommands& commands;
        VulkanTimings& timings;
        VkImage swapchain_image = VK_NULL_HANDLE;
        VkImageView swapchain_image_view = VK_NULL_HANDLE;
        VkExtent2D extent{};
        VulkanCommandList* async = nullptr;
    };
    VulkanCommandList(QueueType queue, const Frame& frame, VulkanResourceManager& resources,
                      VulkanPipelineManager& pipelines, const Sets& sets);
    ~VulkanCommandList() override = default;

    [[nodiscard]] CommandList* async_compute() override {
        return async_;
    }
    [[nodiscard]] QueuePoint signal() override;
    void wait(QueuePoint point) override;
    [[nodiscard]] std::uint32_t frame_slot() const override;

    void begin_label(std::string_view name) override;
    void end_label() noexcept override;
    void transition_swapchain_image(SwapchainImageBarrier barrier) override;
    void begin_rendering(const float clear_color[4], ImageHandle depth_image = ImageHandle{},
                         float clear_depth = 1.0F, AttachmentOps color_ops = {},
                         AttachmentOps depth_ops = {}) override;
    void begin_shadow_rendering(ImageHandle depth_array_image, std::uint32_t layer,
                                std::uint32_t resolution, float clear_depth = 1.0F) override;
    void begin_offscreen_rendering(const OffscreenRenderingDesc& desc) override;
    void end_rendering() override;
    void set_scissor(const ScissorRect& rect) override;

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
    void barriers(std::span<const ImageBarrier> images, std::span<const BufferBarrier> buffers,
                  std::span<const AliasingBarrier> memory) override;
    void fill_buffer(const BufferRange& range, std::uint32_t value) override;
    void dispatch(std::uint32_t group_count_x, std::uint32_t group_count_y,
                  std::uint32_t group_count_z) override;
    using CommandList::bind_group;
    void bind_group(PipelineHandle pipeline, std::string_view group,
                    std::span<const BindGroupResource> resources) override;
    void memory_barrier(ResourceState before, ResourceState after) override;

    // Narrow accessor backing aurore::rhi::vulkan::command_buffer_handle()
    // (spec 0012-editor-shell) - not part of the abstract CommandList
    // interface.
    [[nodiscard]] VkCommandBuffer native_handle() {
        return commands();
    }

private:
    // A command list of Device::run_compute_job or of the async compute queue has no swapchain or
    // render pass: frame and graphics commands throw std::logic_error there instead of recording
    // invalid commands.
    void require_graphics(const char* command) const;
    [[nodiscard]] bool compute_only() const noexcept;
    // The open command buffer, for a command that another queue may have to wait for.
    [[nodiscard]] VkCommandBuffer commands();
    void record_barriers(std::span<VkImageMemoryBarrier2> images,
                         std::span<VkBufferMemoryBarrier2> buffers,
                         std::span<VkMemoryBarrier2> memory);
    // Begins rendering with the viewport and scissor on the whole of `extent`.
    void begin_attachments(std::span<const VkRenderingAttachmentInfo> colors,
                           const VkRenderingAttachmentInfo* depth, VkExtent2D extent);
    void bind_set(const VulkanPipelineRecord& pipeline, std::uint32_t index, VkDescriptorSet set);

    QueueType queue_ = QueueType::Graphics;
    VulkanFrameCommands* frame_commands_ = nullptr; // null in a compute job
    VulkanCommandList* async_ = nullptr;
    // Whether commands() was called since the last split.
    bool recorded_ = false;
    VkCommandBuffer cmd_ = VK_NULL_HANDLE; // null until the first command after a split
    VkImage swapchain_image_ = VK_NULL_HANDLE;
    VkImageView swapchain_image_view_ = VK_NULL_HANDLE;
    VkExtent2D extent_{};
    // The open rendering's area; set_scissor clips to it. Absent outside a rendering.
    std::optional<VkExtent2D> render_area_;
    VulkanResourceManager& resources_;
    VulkanPipelineManager& pipelines_;
    Sets sets_;
    VulkanTimings* timings_ = nullptr;
};

} // namespace aurore::rhi
