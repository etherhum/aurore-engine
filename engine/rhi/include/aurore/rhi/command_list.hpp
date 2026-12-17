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

// Records GPU commands for a single frame. Obtained via
// Device::render_frame()'s callback — never constructed directly.
// Vulkan-free (ADR-0003): only RHI-level types appear here.
class CommandList {
public:
    virtual ~CommandList() = default;

    // Paired pass markers. Frame backends copy the name at begin, emit debug
    // labels where available and measure the interval when timestamps exist.
    // Non-profiling command lists (including isolated jobs) may ignore them.
    virtual void begin_label(std::string_view /*name*/) {}
    virtual void end_label() noexcept {}

    // Raw Synchronization2 primitive (ADR-0006): transitions the current
    // swapchain image between resource states. The Device's frame
    // orchestration calls this around begin_rendering()/end_rendering();
    // application code does not need to call it directly for the M2
    // triangle, but the primitive exists and is exercised every frame,
    // exactly as the Render Graph (Phase 3) will use it later.
    virtual void transition_swapchain_image(SwapchainImageBarrier barrier) = 0;

    // Begins dynamic rendering (VK_KHR_dynamic_rendering) into the
    // current swapchain image, clearing it to `clear_color`
    // (RGBA, 0..1). If `depth_image` is valid (M3, render graph transient
    // depth resource, R2), it is also bound as the depth attachment,
    // cleared to `clear_depth`, and expected to already be in
    // ResourceState::DepthAttachmentWrite (the render graph derives and
    // places this transition — see engine/render_graph).
    virtual void begin_rendering(const float clear_color[4],
                                 ImageHandle depth_image = ImageHandle{},
                                 float clear_depth = 1.0F) = 0;
    virtual void end_rendering() = 0;

    // Depth-only rendering into one specific layer of an image array,
    // at an explicit resolution independent of the swapchain's current
    // extent (spec 0009 T006 — shadow cascade rendering;
    // kShadowMapResolution is unrelated to window size). `depth_array_image`
    // must have been created with ImageDesc::array_layers > 1 and be in
    // ResourceState::DepthAttachmentWrite for the targeted `layer`
    // already (the render graph derives and places this transition, per
    // ADR-0006 — mirrors begin_rendering()'s depth_image contract). No
    // color attachment is bound. Pair with end_rendering() (shared with
    // the color-rendering path — both simply call vkCmdEndRendering).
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
    // section 3, 0021:T001). For a live handle bind_vertex_buffer(b) is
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
    // `first_index` (spec 0006 T009): offset into the currently bound
    // index buffer, in indices - lets a single index/vertex buffer pair
    // be split across multiple draw calls (e.g. different faces of one
    // mesh, each with a different bound material) without needing a
    // separate index buffer per subset. Defaults to 0 (draws from the
    // start), matching every pre-existing call site's behavior exactly.
    // `instance_count`/`first_instance` (ADR-0020 section 3, 0021:T001):
    // instanced draw parameters; the defaults (1, 0) match every
    // pre-existing call site exactly. `first_instance` selects the first
    // element of instance-rate vertex bindings (VertexInputRate::Instance).
    // Throws std::invalid_argument if first_instance + instance_count
    // overflows 32 bits; instance_count == 0 draws nothing.
    virtual void draw_indexed(std::uint32_t index_count, std::uint32_t first_index = 0,
                              std::uint32_t instance_count = 1,
                              std::uint32_t first_instance = 0) = 0;

    // `draw_count` indexed draws whose arguments the GPU reads from `buffer` (BufferUsage::
    // IndirectBuffer) at `offset`, `stride` bytes apart (ADR-0037 section 3, 0038:T003). Each
    // record is kDrawIndexedIndirectCommandSize bytes: index count, instance count, first index,
    // vertex offset (int32) and first instance, all 32-bit. One multi-draw where the device
    // supports multiDrawIndirect, else one call per draw; a non-zero first instance needs
    // drawIndirectFirstInstance, so portable callers bind the instance stream at an offset and
    // write 0. Throws std::invalid_argument for an offset that is not a multiple of 4 or, with
    // draw_count > 1, a stride that is not a multiple of 4 or is smaller than a record; draw_count
    // == 0 draws nothing. The buffer must stay alive until the frame completes.
    virtual void draw_indexed_indirect(BufferHandle buffer, std::uint64_t offset,
                                       std::uint32_t draw_count, std::uint32_t stride) = 0;

    // Uploads `size` bytes of push-constant data at offset 0 (M3's shared
    // pipeline layout push constant range — see vulkan_pipeline.cpp),
    // visible to both vertex and fragment stages.
    virtual void push_constants(PipelineHandle pipeline, const void* data, std::uint32_t size) = 0;

    // Raw Synchronization2 primitive (ADR-0006) for generic (non-swapchain)
    // images, e.g. the render graph's transient depth image or an
    // imported texture (M3, R2). Mirrors transition_swapchain_image but
    // for any ImageHandle created via Device::create_image /
    // create_texture_from_file. The Render Graph (engine/render_graph) is
    // the only intended caller — application code should not need to call
    // this directly.
    virtual void transition_image(ImageHandle image, ResourceState before, ResourceState after) = 0;

    // The subresource-range overload (ADR-0023 section 4, 0024:T001a): transitions exactly
    // `range` (the mip levels and array layers it names, colour aspect) of any image, leaving
    // every other subresource in its own state, so a compute pass can hold one mip level in
    // ComputeWrite while another is in ComputeShaderReadOnly. `before` must be the state the
    // named subresources are in (the RHI tracks no state). Throws std::invalid_argument for a
    // range outside the image (see image_subresource_range_error) or an image that is not live;
    // nothing is recorded then.
    virtual void transition_image(ImageHandle image, const ImageSubresourceRange& range,
                                  ResourceState before, ResourceState after) = 0;

    // Compute dispatch (spec 0008, R3). `bind_pipeline` above already
    // accepts a compute PipelineHandle (opaque as to graphics/compute) -
    // this issues the actual dispatch, mirroring draw()/draw_indexed()'s
    // shape for the compute equivalent. The Render Graph derives and
    // places the compute-write -> fragment-read barrier around this
    // call automatically (ADR-0006) - application/sample code does not
    // need to call transition_image()/transition_swapchain_image()
    // itself for buffers a compute pass writes and a later pass reads.
    virtual void dispatch(std::uint32_t group_count_x, std::uint32_t group_count_y,
                          std::uint32_t group_count_z) = 0;

    // In-frame compute bindings (ADR-0033 section 2, 0035:T001): makes the resources of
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

    // Pass inputs of a full-screen graphics pass (ADR-0034 sections 2 and 6, 0036:T001): makes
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

    // Global (non-resource-specific) Synchronization2 memory barrier
    // (spec 0008, R3) between two ResourceStates - reuses the exact
    // same stage/access translation as transition_image()
    // (vulkan_barriers.cpp's translate_state()), but is not scoped to
    // one RHI-managed BufferHandle/ImageHandle. Needed for spec 0008's
    // light-culling compute pass, whose cluster-range/light-index-list
    // buffers are GPU-internal (owned by the Vulkan backend, mirroring
    // the material/light buffers - not created via
    // Device::create_buffer, so there is no BufferHandle to scope a
    // precise per-resource barrier to). Deliberately coarser than a
    // per-resource barrier (covers all matching shader access, not one
    // specific buffer) — correct and sufficient for this milestone's
    // single compute -> fragment dependency; a fine-grained per-buffer
    // primitive can be added later if multiple independent
    // compute-written resources need independent tracking. The caller
    // (e.g. a compute pass's own execute() callback) issues this
    // directly rather than the render graph deriving it automatically,
    // since the render graph currently only tracks image resources
    // (GraphImageHandle), not buffers - documented as a deliberate,
    // scoped-down deviation from a full buffer-resource-tracking system
    // this milestone does not need (see spec 0008 tasks.md T006).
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
