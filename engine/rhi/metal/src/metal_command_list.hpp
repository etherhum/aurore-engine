#pragma once

#include <aurore/rhi/command_list.hpp>

#include <array>
#include <cstddef>
#include <optional>

#include "metal_arguments.hpp"
#include "metal_pipelines.hpp"
#include "metal_resources.hpp"

namespace aurore::rhi {

// The push constants go through MetalArguments, which has no limit of its own. This is what Vulkan
// 1.4 guarantees, so a pipeline made on a Mac is not refused on Windows.
inline constexpr std::uint32_t kMaxPushConstantSize = 256;

// Records one frame. Parameter blocks, compute and the graph's barriers come with 0048:T008 and
// T009: their commands throw until then.
//
// The clip space is Vulkan's, where +y points down: every rendering has a viewport of negative
// height, so shaders, windings and scissors stay as they are (0048:T004).
//
// Metal has no image layout, and nothing tracks the hazards. Until the graph's barriers are mapped
// (T009), every encoder waits for all earlier work of the queue, so a transition records nothing.
class MetalCommandList final : public CommandList {
public:
    // `target` is the drawable's texture.
    MetalCommandList(MTL4::CommandBuffer& commands, MTL::Texture& target,
                     const MetalResources& resources, const MetalPipelines& pipelines,
                     MetalArguments& arguments, std::uint32_t slot)
        : commands_(commands), target_(target), resources_(resources), pipelines_(pipelines),
          arguments_(arguments), slot_(slot) {}
    // Closes a rendering that an exception left open: Metal refuses to end or drop the command
    // buffer otherwise.
    ~MetalCommandList() override;
    MetalCommandList(const MetalCommandList&) = delete;
    MetalCommandList& operator=(const MetalCommandList&) = delete;
    MetalCommandList(MetalCommandList&&) = delete;
    MetalCommandList& operator=(MetalCommandList&&) = delete;

    [[nodiscard]] std::uint32_t frame_slot() const override {
        return slot_;
    }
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

    void require_no_rendering() const;
    // The open rendering, for `command`.
    [[nodiscard]] MTL4::RenderCommandEncoder& rendering(const char* command) const;
    // The same with a pipeline bound, for a draw.
    [[nodiscard]] MTL4::RenderCommandEncoder& drawing(const char* command);
    // The live image of a depth attachment.
    [[nodiscard]] const MetalImage& depth_image(ImageHandle handle) const;
    void begin(MTL4::RenderPassDescriptor& pass, Extent area);
    void apply(const MetalPipeline& pipeline);
    // The bytes of the bound index buffer from `first_index` on.
    struct Indices {
        MTL::GPUAddress address = 0;
        std::uint64_t bytes = 0;
    };
    [[nodiscard]] Indices indices(const char* command, std::uint32_t first_index) const;

    MTL4::CommandBuffer& commands_;
    MTL::Texture& target_;
    const MetalResources& resources_;
    const MetalPipelines& pipelines_;
    MetalArguments& arguments_;
    std::uint32_t slot_;
    MTL4::RenderCommandEncoder* rendering_ = nullptr; // open between begin_* and end_rendering
    Extent area_;                                     // of that rendering
    // The topology of the pipeline the open rendering has, if any.
    std::optional<MTL::PrimitiveType> primitive_;
    // What a new rendering takes over, as in a Vulkan command buffer.
    PipelineHandle pipeline_;
    Indices indices_;
    std::array<std::byte, kMaxPushConstantSize> constants_{};
};

} // namespace aurore::rhi
