#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>

#include <cstdint>

namespace aurore::rhi {

// Records GPU commands for a single frame. Obtained via
// Device::render_frame()'s callback — never constructed directly.
// Vulkan-free (ADR-0003): only RHI-level types appear here.
class CommandList {
public:
    virtual ~CommandList() = default;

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

    // Dynamic rendering into an owned, non-swapchain color image (spec
    // 0012-editor-shell T003 — the editor's viewport panel; mirrors
    // begin_shadow_rendering's precedent of a separate, purpose-built
    // entry point for a new offscreen-rendering shape rather than
    // overloading begin_rendering's swapchain-only contract, keeping
    // every existing call site's behavior byte-for-byte unchanged).
    // `color_image` must already be in ResourceState::ColorAttachmentWrite
    // (the caller's responsibility, mirrors begin_rendering()/
    // begin_shadow_rendering()'s identical "already transitioned"
    // contract — this milestone's single-pass viewport does not route
    // through the render graph, per spec 0012 plan.md). `depth_image`,
    // if valid, is bound and cleared exactly as begin_rendering()'s does.
    // Pair with end_rendering() (shared across all three
    // begin_*_rendering variants).
    virtual void begin_offscreen_rendering(ImageHandle color_image, ImageHandle depth_image,
                                           const float clear_color[4],
                                           float clear_depth = 1.0F) = 0;

    virtual void bind_pipeline(PipelineHandle pipeline) = 0;
    virtual void bind_vertex_buffer(BufferHandle buffer) = 0;
    virtual void bind_index_buffer(BufferHandle buffer) = 0;
    virtual void draw(std::uint32_t vertex_count) = 0;
    // `first_index` (spec 0006 T009): offset into the currently bound
    // index buffer, in indices - lets a single index/vertex buffer pair
    // be split across multiple draw calls (e.g. different faces of one
    // mesh, each with a different bound material) without needing a
    // separate index buffer per subset. Defaults to 0 (draws from the
    // start), matching every pre-existing call site's behavior exactly.
    virtual void draw_indexed(std::uint32_t index_count, std::uint32_t first_index = 0) = 0;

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

} // namespace aurore::rhi
