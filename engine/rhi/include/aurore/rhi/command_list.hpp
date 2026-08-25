#pragma once

#include <cstdint>

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>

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
    // (RGBA, 0..1).
    virtual void begin_rendering(const float clear_color[4]) = 0;
    virtual void end_rendering() = 0;

    virtual void bind_pipeline(PipelineHandle pipeline) = 0;
    virtual void bind_vertex_buffer(BufferHandle buffer) = 0;
    virtual void draw(std::uint32_t vertex_count) = 0;
};

} // namespace aurore::rhi
