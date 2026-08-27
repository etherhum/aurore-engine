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
};

} // namespace aurore::rhi
