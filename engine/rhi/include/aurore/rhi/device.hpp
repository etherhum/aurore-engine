#pragma once

#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/pipeline.hpp>
#include <aurore/rhi/types.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>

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

    // Compute pipeline (spec 0008, R3 — see pipeline.hpp's
    // ComputePipelineDesc comment for the human-approved architecture
    // context). Shares destroy_pipeline() above — a PipelineHandle is
    // opaque as to whether it is a graphics or compute pipeline
    // underneath, mirroring how the existing handle types are already
    // resource-kind-agnostic at the RHI-consumer level.
    virtual PipelineHandle create_compute_pipeline(const ComputePipelineDesc& desc) = 0;

    // Staging upload for GPU buffers.
    virtual void upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                                    std::size_t size) = 0;

    // Loads a 2D image from disk (via stb_image), uploads it to a
    // GPU-resident sampled image, and registers it in the global bindless
    // descriptor set (R3/R4). Returns an invalid Texture (see
    // Texture::valid()) on failure.
    virtual Texture create_texture_from_file(const std::filesystem::path& path) = 0;
    // Frees the bindless descriptor slot and destroys the underlying image.
    virtual void destroy_texture(Texture texture) = 0;

    // Material parameter storage (spec 0006, R2/R4) — allocates a slot
    // in the engine's single fixed-capacity material parameter storage
    // buffer, copies `size` bytes (the caller's MaterialParams struct;
    // the RHI deals only in raw bytes, per ADR-0003 — it does not know
    // about `aurore::materials::MaterialParams`) into it, and returns
    // the slot index (to be carried in the push constant's
    // material_index field by the caller). Returns
    // kInvalidBindlessIndex-style behavior is not defined here — a
    // fixed-capacity allocator failure is a hard error (see
    // implementation), not a silent invalid-slot return, since silently
    // continuing with a wrong index would corrupt another material's
    // data.
    [[nodiscard]] virtual std::uint32_t create_material(const void* data, std::size_t size) = 0;
    // Overwrites an already-allocated material's parameters in place
    // (same slot, no new allocation) — used when a MaterialInstance's
    // parameters change after creation.
    virtual void update_material(std::uint32_t material_index, const void* data,
                                 std::size_t size) = 0;
    // Frees a material's slot (deferred, mirrors destroy_texture's
    // deferred-deletion-queue pattern, R4) so it cannot be reallocated
    // to a new material while an in-flight command buffer may still be
    // reading the old data through that slot index.
    virtual void destroy_material(std::uint32_t material_index) = 0;

    // Scene light data (spec 0008, R1/R3) — overwrites the engine's
    // fixed-capacity light data storage buffer in place with
    // `light_count` LightData-sized entries (Vulkan-free per ADR-0003 —
    // the RHI only ever sees raw bytes, never
    // `aurore::lighting::LightData` directly). Lights are uploaded as
    // one dense array each time (no per-light slot allocator/create-
    // destroy pair — spec 0008 plan.md's "Light population": the *set*
    // of active lights doesn't grow/shrink at runtime in this
    // milestone, unlike M6's materials).
    virtual void update_lights(const void* data, std::uint32_t light_count) = 0;

    // Orchestrates rendering a single frame:
    // 1. Acquires swapchain image.
    // 2. Begins command recording and invokes `record_commands(cmd)`.
    // 3. Submits recorded commands with frame fences and semaphores.
    // 4. Presents swapchain image.
    // Returns true on success, false if frame was skipped (e.g. zero-sized window).
    virtual bool render_frame(const std::function<void(CommandList&)>& record_commands) = 0;
};

} // namespace aurore::rhi
