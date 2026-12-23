#pragma once

#include <aurore/rhi/command_list.hpp>

#include <array>
#include <cstddef>
#include <optional>

#include "metal_arguments.hpp"
#include "metal_bind_groups.hpp"
#include "metal_pipelines.hpp"
#include "metal_resources.hpp"

namespace aurore::rhi {

// The push constants go through MetalArguments, which has no limit of its own. This is what Vulkan
// 1.4 guarantees, so a pipeline made on a Mac is not refused on Windows.
inline constexpr std::uint32_t kMaxPushConstantSize = 256;

// What a recording reads and writes besides its command buffer.
struct MetalRecordingState {
    MetalResources& resources;
    MetalPipelines& pipelines;
    const MetalBindGroups& groups;
    MetalArguments& arguments;
};

// What a frame has and a compute job has not.
struct MetalFrame {
    MTL::Texture& target; // of the drawable
    std::uint32_t slot = 0;
};

// Records one frame, or one compute job without `frame`. The batch of barriers of the graph comes
// with 0048:T009 and throws until then.
//
// The clip space is Vulkan's, where +y points down: every rendering has a viewport of negative
// height, so shaders, windings and scissors stay as they are (0048:T004).
//
// Metal has no image layout, and nothing tracks the hazards. Until the graph's barriers are mapped
// (T009), every encoder waits for all earlier work of the queue. The dispatches and fills of one
// encoder run side by side, so a transition or a memory barrier between two of them makes all that
// follow wait for all before.
class MetalCommandList final : public CommandList {
public:
    MetalCommandList(MTL4::CommandBuffer& commands, const MetalRecordingState& state,
                     std::optional<MetalFrame> frame)
        : commands_(commands), resources_(state.resources), pipelines_(state.pipelines),
          groups_(state.groups), arguments_(state.arguments), frame_(frame) {}
    // Closes the open encoder. Metal refuses to end or drop the command buffer otherwise.
    ~MetalCommandList() override;
    MetalCommandList(const MetalCommandList&) = delete;
    MetalCommandList& operator=(const MetalCommandList&) = delete;
    MetalCommandList(MetalCommandList&&) = delete;
    MetalCommandList& operator=(MetalCommandList&&) = delete;

    [[nodiscard]] std::uint32_t frame_slot() const override;
    void transition_swapchain_image(SwapchainImageBarrier barrier) override;
    void begin_rendering(const float clear_color[4], ImageHandle depth_image, float clear_depth,
                         AttachmentOps color_ops, AttachmentOps depth_ops) override;
    void begin_shadow_rendering(ImageHandle depth_array_image, std::uint32_t layer,
                                std::uint32_t resolution, float clear_depth) override;
    void begin_offscreen_rendering(const OffscreenRenderingDesc& desc) override;
    void end_rendering() override;
    void set_scissor(const ScissorRect& rect) override;

    void bind_pipeline(PipelineHandle pipeline) override;
    void bind_vertex_buffer(BufferHandle buffer) override;
    void bind_vertex_buffers(std::uint32_t first_binding, std::span<const BufferHandle> buffers,
                             std::span<const std::uint64_t> offsets) override;
    void bind_index_buffer(BufferHandle buffer) override;
    void draw(std::uint32_t vertex_count) override;
    void draw_indexed(std::uint32_t index_count, std::uint32_t first_index,
                      std::uint32_t instance_count, std::uint32_t first_instance) override;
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

private:
    struct Extent {
        std::uint32_t width = 0;
        std::uint32_t height = 0;
    };

    // Throws std::logic_error in a compute job.
    void require_graphics(const char* command) const;
    void require_no_rendering(const char* command) const;
    // The open rendering, for `command`.
    [[nodiscard]] MTL4::RenderCommandEncoder& rendering(const char* command) const;
    // The same with a pipeline bound, for a draw.
    [[nodiscard]] MTL4::RenderCommandEncoder& drawing(const char* command);
    // The live image of a depth attachment.
    [[nodiscard]] const MetalImage& depth_image(ImageHandle handle) const;
    void begin(MTL4::RenderPassDescriptor& pass, Extent area);
    // The open compute encoder, for `command`, or a new one.
    [[nodiscard]] MTL4::ComputeCommandEncoder& compute(const char* command);
    void end_compute();
    // What the open compute encoder runs from here on waits for what it ran so far.
    void order();
    // Binds `address` at the slots `pipeline` has in its two stages, if any.
    void bind(const MetalPipeline& pipeline, MTL::GPUAddress address,
              std::optional<std::uint32_t> first, std::optional<std::uint32_t> fragment);
    void apply(const MetalPipeline& pipeline);
    // The bytes of the bound index buffer from `first_index` on.
    struct Indices {
        MTL::GPUAddress address = 0;
        std::uint64_t bytes = 0;
    };
    [[nodiscard]] Indices indices(const char* command, std::uint32_t first_index) const;

    MTL4::CommandBuffer& commands_;
    MetalResources& resources_;
    MetalPipelines& pipelines_;
    const MetalBindGroups& groups_;
    MetalArguments& arguments_;
    std::optional<MetalFrame> frame_;
    MTL4::RenderCommandEncoder* rendering_ = nullptr; // open between begin_* and end_rendering
    Extent area_;                                     // of that rendering
    // The topology of the pipeline the open rendering has, if any.
    std::optional<MTL::PrimitiveType> primitive_;
    MTL4::ComputeCommandEncoder* compute_ = nullptr; // open until a rendering begins
    bool compute_ready_ = false; // that encoder has the bound pipeline and its table
    // What a new encoder takes over, as in a Vulkan command buffer.
    PipelineHandle pipeline_;
    PipelineHandle compute_pipeline_;
    Indices indices_;
    std::array<std::byte, kMaxPushConstantSize> constants_{};
};

} // namespace aurore::rhi
