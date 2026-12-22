#pragma once

#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>

namespace aurore::rhi {

// The size of one draw_indexed_indirect record (VkDrawIndexedIndirectCommand): five 32-bit words.
inline constexpr std::uint32_t kDrawIndexedIndirectCommandSize = 20;

// What an attachment holds when a pass begins, and whether its result is kept. Discard leaves
// undefined contents; on tile GPUs it saves the memory traffic of a load or a store.
enum class LoadOp : std::uint8_t { Clear, Load, Discard };
enum class StoreOp : std::uint8_t { Store, Discard };

struct AttachmentOps {
    LoadOp load = LoadOp::Clear;
    StoreOp store = StoreOp::Store;

    friend constexpr bool operator==(const AttachmentOps&, const AttachmentOps&) noexcept = default;
};

// The clear values apply to LoadOp::Clear. Without a colour image the pass is depth-only.
struct OffscreenRenderingDesc {
    ImageHandle color_image{};
    ImageHandle depth_image{};
    std::array<float, 4> clear_color{};
    float clear_depth = 1.0F;
    ImageHandle auxiliary_color_image{};
    std::array<std::uint32_t, 4> auxiliary_clear_color{};
    AttachmentOps color_ops{};
    AttachmentOps depth_ops{};
    AttachmentOps auxiliary_ops{};
    // The layer of a depth array to render into.
    std::uint32_t depth_layer = 0;
};

// A clip rectangle in pixels of the current rendering, from its top-left corner (ADR-0047
// Decision 3). kWholeRenderArea covers any rendering.
struct ScissorRect {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    friend constexpr bool operator==(const ScissorRect&, const ScissorRect&) noexcept = default;
};
inline constexpr ScissorRect kWholeRenderArea{
    .x = 0, .y = 0, .width = ~std::uint32_t{0}, .height = ~std::uint32_t{0}};

// The rectangle CommandList::set_scissor applies in a render area of `area_width` x
// `area_height` pixels: the intersection of both, empty (zero width or height) when they do not
// overlap. nullopt for an invalid rectangle, whose right or bottom edge is beyond 32 bits.
[[nodiscard]] constexpr std::optional<ScissorRect>
clip_scissor(const ScissorRect& rect, std::uint32_t area_width,
             std::uint32_t area_height) noexcept {
    constexpr std::uint32_t kMax = ~std::uint32_t{0};
    if (rect.width > kMax - rect.x || rect.height > kMax - rect.y) {
        return std::nullopt;
    }
    const std::uint32_t left = std::min(rect.x, area_width);
    const std::uint32_t top = std::min(rect.y, area_height);
    const std::uint32_t right = std::min(rect.x + rect.width, area_width);
    const std::uint32_t bottom = std::min(rect.y + rect.height, area_height);
    return ScissorRect{.x = left, .y = top, .width = right - left, .height = bottom - top};
}

// Records GPU commands for one frame (Device::render_frame) or one compute job
// (Device::run_compute_job); never constructed by callers. Backend-free (ADR-0003).
class CommandList {
public:
    virtual ~CommandList() = default;

    // Paired pass markers. Frame backends copy the name at begin, emit debug
    // labels where available and measure the interval when timestamps exist.
    // Non-profiling command lists (including isolated jobs) may ignore them.
    virtual void begin_label(std::string_view /*name*/) {}
    virtual void end_label() noexcept {}

    // The list that records this frame's work for the async compute queue, or nullptr without
    // DeviceCapabilities::async_compute and in a compute job. It takes the commands of a compute
    // job. It belongs to this list and is the same one for the whole frame.
    //
    // The two queues run side by side. The async work of a frame starts after all graphics work of
    // earlier frames and after the uploads; any other order needs signal() and wait(), which also
    // make the results of one queue visible to the other. A barrier recorded on one queue does not
    // wait for the other.
    [[nodiscard]] virtual CommandList* async_compute() {
        return nullptr;
    }
    // The point after everything recorded on this list so far, for a wait() of the other list in
    // the same frame. Both calls may split the work into submissions: never inside a label or a
    // rendering, and what is bound must be bound again.
    [[nodiscard]] virtual QueuePoint signal() {
        return {};
    }
    // What this list records from here on runs after `point`. A point of its own queue, or one it
    // already waited for, records nothing.
    virtual void wait(QueuePoint /*point*/) {}

    // The frame ring slot this frame records into, below Device::frames_in_flight() (ADR-0047
    // Decision 3). When the recording callback of Device::render_frame starts, the previous frame
    // of this slot has completed on the GPU, so data that belongs to the slot (a CpuToGpu range
    // per slot, written during recording) has no GPU reader left; it stays in use until the
    // slot's next recording starts. Each frame that runs its callback takes the next slot in
    // turn, even if the callback throws; a skipped frame (render_frame returning false without
    // calling it) takes none. The async_compute() list returns the same slot. A compute job has
    // no slot: its list throws std::logic_error.
    [[nodiscard]] virtual std::uint32_t frame_slot() const = 0;

    // Transitions the current swapchain image between states (ADR-0006). The device's frame
    // orchestration calls it around begin_rendering()/end_rendering().
    virtual void transition_swapchain_image(SwapchainImageBarrier barrier) = 0;

    // Begins dynamic rendering into the current swapchain image, by default cleared to
    // `clear_color` (RGBA, 0..1) and stored. A valid `depth_image` is bound as the depth attachment
    // (`clear_depth`, `depth_ops`); it must already be in ResourceState::DepthAttachmentWrite.
    virtual void begin_rendering(const float clear_color[4],
                                 ImageHandle depth_image = ImageHandle{}, float clear_depth = 1.0F,
                                 AttachmentOps color_ops = {}, AttachmentOps depth_ops = {}) = 0;
    virtual void end_rendering() = 0;

    // Depth-only rendering into one `layer` of an image array at a square `resolution`
    // independent of the swapchain extent (shadow cascades). `depth_array_image` has
    // ImageDesc::array_layers > 1 and the layer is already in ResourceState::DepthAttachmentWrite.
    // No colour attachment is bound. Pair with end_rendering().
    virtual void begin_shadow_rendering(ImageHandle depth_array_image, std::uint32_t layer,
                                        std::uint32_t resolution, float clear_depth = 1.0F) = 0;

    // Owned offscreen color/depth rendering with one optional R32G32_UINT
    // auxiliary attachment (ADR-0017), or depth-only rendering. All images must share the
    // primary extent and already be in their attachment-write states. The caller
    // owns first-use and same-state reuse barriers. Auxiliary clears are
    // unsigned words, never floats. Pair with end_rendering().
    virtual void begin_offscreen_rendering(const OffscreenRenderingDesc& desc) = 0;

    // Limits the draws that follow in the current rendering to `rect`, clipped to the render
    // area by clip_scissor; an empty result draws nothing. Every begin_* call resets the scissor
    // to the whole render area, so nothing carries over from one rendering to the next. Throws
    // std::invalid_argument for a rectangle clip_scissor rejects and std::logic_error outside a
    // rendering or in a compute list; nothing is recorded then.
    virtual void set_scissor(const ScissorRect& rect) = 0;

    virtual void bind_pipeline(PipelineHandle pipeline) = 0;
    virtual void bind_vertex_buffer(BufferHandle buffer) = 0;
    // Binds `buffers.size()` vertex buffers to consecutive bindings starting
    // at `first_binding`, each at its byte offset in `offsets` (ADR-0020
    // section 3). For a live handle bind_vertex_buffer(b) is
    // equivalent to bind_vertex_buffers(0, {b}, {0}); unlike
    // bind_vertex_buffer, a handle that is not live is rejected. Throws
    // std::invalid_argument for an empty span, an offsets span of a
    // different size, a binding range beyond 16 bindings (the
    // Vulkan-guaranteed minimum limit) or a buffer handle that is not live.
    virtual void bind_vertex_buffers(std::uint32_t first_binding,
                                     std::span<const BufferHandle> buffers,
                                     std::span<const std::uint64_t> offsets) = 0;
    virtual void bind_index_buffer(BufferHandle buffer) = 0;
    virtual void draw(std::uint32_t vertex_count) = 0;
    // `first_index` is an offset into the bound index buffer, in indices, so one buffer pair can
    // serve several draws (one per sub-mesh). `instance_count`/`first_instance` are the instanced
    // draw parameters (ADR-0020 section 3); `first_instance` selects the first element of
    // instance-rate bindings (VertexInputRate::Instance). Throws std::invalid_argument if
    // first_instance + instance_count overflows 32 bits; instance_count == 0 draws nothing.
    virtual void draw_indexed(std::uint32_t index_count, std::uint32_t first_index = 0,
                              std::uint32_t instance_count = 1,
                              std::uint32_t first_instance = 0) = 0;

    // `draw_count` indexed draws whose arguments the GPU reads from `buffer` (BufferUsage::
    // IndirectBuffer) at `offset`, `stride` bytes apart (ADR-0037 section 3). Each
    // record is kDrawIndexedIndirectCommandSize bytes: index count, instance count, first index,
    // vertex offset (int32) and first instance, all 32-bit. One multi-draw where the device
    // supports multiDrawIndirect, else one call per draw; a non-zero first instance needs
    // drawIndirectFirstInstance, so portable callers bind the instance stream at an offset and
    // write 0. Throws std::invalid_argument for an offset that is not a multiple of 4 or, with
    // draw_count > 1, a stride that is not a multiple of 4 or is smaller than a record; draw_count
    // == 0 draws nothing. The buffer must stay alive until the frame completes.
    virtual void draw_indexed_indirect(BufferHandle buffer, std::uint64_t offset,
                                       std::uint32_t draw_count, std::uint32_t stride) = 0;

    // Uploads `size` bytes of push-constant data at offset 0 of the range `pipeline` declared
    // (push_constant_size; `size` must fit in it), visible to every stage of `pipeline`. Push after
    // each bind_pipeline: a pipeline with another range size does not keep earlier data.
    virtual void push_constants(PipelineHandle pipeline, const void* data, std::uint32_t size) = 0;

    // Transitions every subresource of an image created by this device (ADR-0006). `before` is
    // the state it is in: the RHI tracks no image state, so the render graph or the pass that
    // owns the image records each transition.
    virtual void transition_image(ImageHandle image, ResourceState before, ResourceState after) = 0;

    // The subresource-range overload (ADR-0023 section 4): transitions exactly
    // `range` (the mip levels and array layers it names, colour aspect) of any image, leaving
    // every other subresource in its own state, so a compute pass can hold one mip level in
    // ComputeWrite while another is in ComputeShaderReadOnly. `before` must be the state the
    // named subresources are in (the RHI tracks no state). Throws std::invalid_argument for a
    // range outside the image (see image_subresource_range_error) or an image that is not live;
    // nothing is recorded then.
    virtual void transition_image(ImageHandle image, const ImageSubresourceRange& range,
                                  ResourceState before, ResourceState after) = 0;

    // Records every barrier as one batch, so the GPU waits once for all of them (ADR-0044
    // Decision 1). The render graph derives them; the same rules as transition_image apply.
    // Throws std::invalid_argument for an image or buffer that is not live or a range outside its
    // image; nothing is recorded then. An empty batch records nothing. The layout change of an
    // image barrier that discards also waits for `memory`, so an image can take over aliased
    // memory.
    virtual void barriers(std::span<const ImageBarrier> images,
                          std::span<const BufferBarrier> buffers,
                          std::span<const AliasingBarrier> memory = {}) = 0;

    // Writes `value` to every 32-bit word of a range of a TransferDst buffer in the TransferDst
    // state. Throws std::invalid_argument for a buffer that is not live, or an empty, unaligned (4
    // bytes) or too large range.
    virtual void fill_buffer(const BufferRange& range, std::uint32_t value) = 0;

    // Dispatches the bound compute pipeline (bind_pipeline takes either kind). The caller orders
    // what the dispatch writes before its readers with transition_image or memory_barrier.
    virtual void dispatch(std::uint32_t group_count_x, std::uint32_t group_count_y,
                          std::uint32_t group_count_z) = 0;

    // Binds `resources` as the parameter block `group` of `pipeline` (the name of the shader's
    // ParameterBlock variable, a resource per field by name, see bind_group_error) for the draws or
    // dispatches of that pipeline recorded after it, until the next call. Call it again after
    // binding another pipeline; its order with bind_pipeline of the same pipeline does not matter.
    // The group is written for this call and recycled once the frame or the job completed, so a
    // pass may bind as many as it needs (one per mip level of a chain). The RHI tracks no image
    // state: the caller has every subresource it names in ComputeWrite (written) or
    // ComputeShaderReadOnly / ShaderReadOnly (sampled) when the GPU uses it, and orders buffer
    // writes with memory_barrier. Throws std::invalid_argument, after logging one error and
    // recording nothing, for a pipeline that is not live, a block it does not declare or resources
    // that do not fill it.
    virtual void bind_group(PipelineHandle pipeline, std::string_view group,
                            std::span<const BindGroupResource> resources) = 0;
    void bind_group(PipelineHandle pipeline, std::string_view group,
                    std::initializer_list<BindGroupResource> resources) {
        bind_group(pipeline, group,
                   std::span<const BindGroupResource>(resources.begin(), resources.size()));
    }

    // Global memory barrier between two states, with the stage and access mapping of
    // transition_image but not scoped to one resource: it orders every matching access, which
    // covers the buffers (such as the light-culling lists) that the render graph does not track.
    // The pass that writes them records it.
    virtual void memory_barrier(ResourceState before, ResourceState after) = 0;
};

class ScopedLabel {
public:
    ScopedLabel(CommandList& commands, std::string_view name) : commands_(commands) {
        commands_.begin_label(name);
    }
    ~ScopedLabel() {
        commands_.end_label();
    }

    ScopedLabel(const ScopedLabel&) = delete;
    ScopedLabel& operator=(const ScopedLabel&) = delete;
    ScopedLabel(ScopedLabel&&) = delete;
    ScopedLabel& operator=(ScopedLabel&&) = delete;

private:
    CommandList& commands_;
};

} // namespace aurore::rhi
