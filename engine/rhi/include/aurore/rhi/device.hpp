#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/pipeline.hpp>
#include <aurore/rhi/types.hpp>

namespace aurore::rhi {

struct DeviceDesc {
    void* native_window_handle = nullptr;
    int width = 1280;
    int height = 720;
    bool enable_validation = true;
};

// Abstract RHI Device interface. Vulkan-free (ADR-0003).
// Provides resource management, pipeline creation, and frame orchestration.
class Device {
public:
    virtual ~Device() = default;

    // Creates the concrete backend implementation (currently Vulkan).
    static std::unique_ptr<Device> create(const DeviceDesc& desc);

    // Waits for all pending GPU work to finish.
    virtual void wait_idle() = 0;

    // Resizes swapchain on window resize events.
    virtual void resize_swapchain(int width, int height) = 0;

    // Buffer lifecycle.
    virtual BufferHandle create_buffer(const BufferDesc& desc) = 0;
    virtual void destroy_buffer(BufferHandle buffer) = 0;

    // Image lifecycle.
    virtual ImageHandle create_image(const ImageDesc& desc) = 0;
    virtual void destroy_image(ImageHandle image) = 0;

    // Pipeline lifecycle.
    virtual PipelineHandle create_graphics_pipeline(const GraphicsPipelineDesc& desc) = 0;
    virtual void destroy_pipeline(PipelineHandle pipeline) = 0;

    // Staging upload for GPU buffers.
    virtual void upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data, std::size_t size) = 0;

    // Orchestrates rendering a single frame:
    // 1. Acquires swapchain image.
    // 2. Begins command recording and invokes `record_commands(cmd)`.
    // 3. Submits recorded commands with frame fences and semaphores.
    // 4. Presents swapchain image.
    // Returns true on success, false if frame was skipped (e.g. zero-sized window).
    virtual bool render_frame(const std::function<void(CommandList&)>& record_commands) = 0;
};

} // namespace aurore::rhi
