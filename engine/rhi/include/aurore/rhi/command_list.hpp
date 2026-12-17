#pragma once

#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace aurore::rhi {

// The size of one draw_indexed_indirect record (VkDrawIndexedIndirectCommand): five 32-bit words.
inline constexpr std::uint32_t kDrawIndexedIndirectCommandSize = 20;

struct OffscreenRenderingDesc {
    ImageHandle color_image{};
    ImageHandle depth_image{};
    std::array<float, 4> clear_color{};
    float clear_depth = 1.0F;
    ImageHandle auxiliary_color_image{};
    std::array<std::uint32_t, 4> auxiliary_clear_color{};
};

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

    // Transitions the current swapchain image between states (ADR-0006). The device's frame
    // orchestration calls it around begin_rendering()/end_rendering().
    virtual void transition_swapchain_image(SwapchainImageBarrier barrier) = 0;

    // Begins dynamic rendering into the current swapchain image, clearing it to `clear_color`
    // (RGBA, 0..1). A valid `depth_image` is bound as the depth attachment and cleared to
    // `clear_depth`; it must already be in ResourceState::DepthAttachmentWrite.
    virtual void begin_rendering(const float clear_color[4],
                                 ImageHandle depth_image = ImageHandle{},
                                 float clear_depth = 1.0F) = 0;
    virtual void end_rendering() = 0;

    // Depth-only rendering into one `layer` of an image array at a square `resolution`
    // independent of the swapchain extent (shadow cascades). `depth_array_image` has
    // ImageDesc::array_layers > 1 and the layer is already in ResourceState::DepthAttachmentWrite.
    // No colour attachment is bound. Pair with end_rendering().
    virtual void begin_shadow_rendering(ImageHandle depth_array_image, std::uint32_t layer,
                                        std::uint32_t resolution, float clear_depth = 1.0F) = 0;

    // Owned offscreen color/depth rendering with one optional R32G32_UINT
    // auxiliary attachment (ADR-0017). All images must share the primary
    // extent and already be in their attachment-write states. The caller
    // owns first-use and same-state reuse barriers. Auxiliary clears are
    // unsigned words, never floats. Pair with end_rendering().
    virtual void begin_offscreen_rendering(const OffscreenRenderingDesc& desc) = 0;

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

    // Uploads `size` bytes of push-constant data at offset 0 of the pipeline layout's shared
    // range, visible to every stage of `pipeline`.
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

    // Dispatches the bound compute pipeline (bind_pipeline takes either kind). The caller orders
    // what the dispatch writes before its readers with transition_image or memory_barrier.
    virtual void dispatch(std::uint32_t group_count_x, std::uint32_t group_count_y,
                          std::uint32_t group_count_z) = 0;

    // In-frame compute bindings (ADR-0033 section 2): makes the resources of
    // `resources` visible to the compute shaders of `compute_pipeline` at set
    // kComputeJobDescriptorSet (the bindings of ComputeJobDesc), for the dispatches of
    // compute_pipeline (or of a pipeline with an identical layout, including its push-constant
    // size) recorded after it until the next call; call it again after binding another pipeline.
    // Only inside Device::render_frame's callback: each call takes a fresh descriptor set from the
    // frame slot's pool (recycled when that slot begins again, after its fence), and the transient
    // views it creates live until that frame completed. The bind order with bind_pipeline does not
    // matter (both use the pipeline's layout). The RHI tracks no image state: the caller
    // transitions every subresource it names (ComputeWrite for a storage output,
    // ComputeShaderReadOnly for a sampled input) before dispatching and into its next state after
    // (ShaderReadOnly for fragment reads, ComputeShaderReadOnly for later compute reads), and
    // orders buffer writes with memory_barrier.
    // Throws std::invalid_argument (after logging one error) for an invalid `resources` (see
    // compute_job_desc_error) or a pipeline that is not a live compute pipeline;
    // std::runtime_error when the frame already recorded kMaxComputeBindsPerFrame binds; and
    // std::logic_error inside a Device::run_compute_job callback, whose single set is fixed by the
    // job's ComputeJobDesc (bind_pipeline binds it). Nothing is recorded when it throws, but the
    // caller must catch the exception inside the render_frame callback: an exception that leaves
    // render_frame abandons the acquired frame unsubmitted with its fence unsignalled, and the next
    // render_frame then waits on that fence forever (true of any throwing command-list call).
    virtual void bind_compute_resources(PipelineHandle compute_pipeline,
                                        const ComputeJobDesc& resources) = 0;

    // Pass inputs of a full-screen graphics pass (ADR-0034 sections 2 and 6): makes
    // `inputs` (see pass_inputs_error) visible to the fragment shader of `graphics_pipeline` at
    // set kPassInputDescriptorSet, for the draws recorded after it until the next call. Only inside
    // Device::render_frame's callback; each call takes a fresh descriptor set from the frame slot's
    // pool (recycled when that slot begins again). The RHI tracks no image state: the caller moves
    // both images to ShaderReadOnly before the draw and back to their attachment states before
    // rendering into them again. Throws std::invalid_argument (after logging one error) for invalid
    // inputs or a pipeline that is not a live graphics pipeline, std::runtime_error when the frame
    // already recorded kMaxPassInputBindsPerFrame binds, and std::logic_error inside a compute job.
    // Nothing is recorded when it throws (the render_frame caveat of bind_compute_resources
    // applies).
    virtual void bind_pass_inputs(PipelineHandle graphics_pipeline, const PassInputs& inputs) = 0;

    // Global memory barrier between two states, with the stage and access mapping of
    // transition_image but not scoped to one resource: it orders every matching access, which
    // covers buffers (RHI handles or backend-internal ones such as the light-culling lists) that
    // the render graph does not track. The pass that writes them records it.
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
