#pragma once

#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/pipeline.hpp>
#include <aurore/rhi/types.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace aurore::rhi {

struct DeviceDesc {
    void* native_window_handle = nullptr;
    int width = 1280;
    int height = 720;
    bool enable_validation = true;
};

struct GpuPassTiming {
    std::string name;
    std::optional<double> milliseconds;
};

// Abstract RHI Device interface. Vulkan-free (ADR-0003).
// Provides resource management, pipeline creation, and frame orchestration.
class Device {
public:
    virtual ~Device() = default;

    // Poll on the frame thread before render_frame. The most recent completed
    // submission supplies the names in recording order. An absent duration
    // means timestamps were unavailable. Consume the span before the next poll
    // or frame. Backends without profiling return an empty span.
    [[nodiscard]] virtual std::span<const GpuPassTiming> gpu_timings() {
        return {};
    }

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

    // ADR-0017's bounded synchronous readback. Requires a live, single-layer
    // R32G32_UINT image with ColorAttachment|TransferSrc usage resting in
    // ColorAttachmentWrite, outside render_frame recording on the render
    // thread. The backend restores that state and returns both raw words
    // after private fence completion and host visibility/invalidation.
    // Invalid/unavailable input returns nullopt, not a background value.
    [[nodiscard]] virtual std::optional<std::array<std::uint32_t, 2>>
    read_image_pixel_uint2_sync(ImageHandle image, std::uint32_t x, std::uint32_t y) = 0;

    // ADR-0040 colour readback on the render thread outside recording. Requires
    // a live single-layer, single-mip 2D R8G8B8A8_SRGB target with ColorAttachment,
    // Sampled and TransferSrc usage. The caller supplies it in ShaderReadOnly and
    // the backend restores that state. Rows start at (x,y) in image coordinates,
    // tightly packed in increasing y, with no colour conversion. Empty, out-of-bounds
    // or over-64 MiB regions and unavailable targets return nullopt.
    [[nodiscard]] virtual std::optional<std::vector<std::uint8_t>>
    read_image_rgba8_sync(ImageHandle image, std::uint32_t x, std::uint32_t y, std::uint32_t width,
                          std::uint32_t height) = 0;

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
    // Creates a 2D RGBA8 texture from caller-supplied pixels (tightly packed,
    // width * height * 4 bytes, rows top-down) and registers it in the bindless
    // descriptor set (ADR-0021 section 3). `desc.format` selects the colour-space
    // role (R8G8B8A8_SRGB colour / R8G8B8A8_UNORM linear data); `desc.generate_mips`
    // builds the full mip chain. The upload is synchronous on the render thread.
    // Returns an invalid Texture (and logs an error) for an invalid desc or pixel
    // span (see texture_desc_error), when the backend cannot generate mips for the
    // format, or when the bindless texture capacity is exhausted. Release with
    // destroy_texture.
    [[nodiscard]] virtual Texture create_texture(const TextureDesc& desc,
                                                 std::span<const std::byte> pixels) = 0;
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
    // Replaces an already-allocated material's parameters (same slot, no new allocation) - used
    // when a MaterialInstance's parameters change after creation. Like update_lights, the data is
    // queued and reaches the GPU at the start of the next render_frame() (ordered after every
    // earlier frame's reads, 0022:T003a), so a frame still executing never reads a torn record;
    // the latest call before a frame wins.
    virtual void update_material(std::uint32_t material_index, const void* data,
                                 std::size_t size) = 0;
    // Frees a material's slot (deferred, mirrors destroy_texture's
    // deferred-deletion-queue pattern, R4) so it cannot be reallocated
    // to a new material while an in-flight command buffer may still be
    // reading the old data through that slot index.
    virtual void destroy_material(std::uint32_t material_index) = 0;

    // The slots of the bindless texture table and of the material table that are still free
    // (0023:T005a, ADR-0022 section 3): capacity minus the slots in use, where a slot whose
    // texture or material was destroyed counts as in use until the deferred destruction frees it,
    // exactly as allocation sees it. Read-only and never throws; the asset layer uses them to
    // keep a reserve for the scene when it loads transient preview assets.
    [[nodiscard]] virtual std::uint32_t free_texture_slots() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t free_material_slots() const noexcept = 0;

    // Scene light data (spec 0008, R1/R3) — overwrites the engine's
    // fixed-capacity light data storage buffer with
    // `light_count` LightData-sized entries (Vulkan-free per ADR-0003 —
    // the RHI only ever sees raw bytes, never
    // `aurore::lighting::LightData` directly). Lights are uploaded as
    // one dense array each time (no per-light slot allocator/create-
    // destroy pair — spec 0008 plan.md's "Light population": the *set*
    // of active lights doesn't grow/shrink at runtime in this
    // milestone, unlike M6's materials). The data is queued and reaches the
    // GPU at the start of the next render_frame() (ordered after every
    // earlier frame's reads, 0021:T001a), so a call made inside a
    // render_frame() callback takes effect one frame later; the latest
    // call before a frame wins.
    virtual void update_lights(const void* data, std::uint32_t light_count) = 0;

    // Binds an already-created shadow map depth image array (spec 0009
    // T007/T009 — ImageDesc::array_layers > 1, D32_SFLOAT) as the
    // engine's single shadow map array descriptor
    // (kShadowMapArrayDescriptorBinding), sampled via the dedicated
    // hardware-PCF comparison sampler (not the bindless array's default
    // sampler). Vulkan-free (ADR-0003) — takes an ImageHandle, not a
    // VkImageView. The Vulkan backend calls this itself at device-init
    // time on its own engine-owned shadow map image (spec 0009 T009,
    // see shadow_map_image() below) — exposed publicly mainly so it
    // remains independently testable/usable, not because callers need
    // to invoke it in normal use.
    virtual void bind_shadow_map_array(ImageHandle image) = 0;

    // The engine's single, permanently-allocated shadow map depth image
    // array (spec 0009 T009) — created at device-init time
    // (kCascadeCount layers, kShadowMapResolution x
    // kShadowMapResolution, D32_SFLOAT) and already bound to
    // kShadowMapArrayDescriptorBinding via bind_shadow_map_array()
    // above. Callers (the shadow-casting render pass, spec 0009 T010)
    // use this handle to render depth-only into one layer at a time via
    // CommandList::begin_shadow_rendering().
    [[nodiscard]] virtual ImageHandle shadow_map_image() const = 0;

    // Per-cascade shadow view-projection data (spec 0009 T009) —
    // overwrites the engine's fixed-capacity shadow cascade storage
    // buffer with `cascade_count` ShadowCascadeData-sized
    // entries (Vulkan-free per ADR-0003 — the RHI only ever sees raw
    // bytes, never `aurore::shadows::ShadowCascadeData` directly).
    // Mirrors update_lights()'s shape exactly. Recomputed and
    // re-uploaded once per frame by the caller (the camera moves every
    // frame — no caching, per spec.md's non-goals). Applied at the start
    // of the next render_frame() exactly like update_lights().
    virtual void update_shadow_cascades(const void* data, std::uint32_t cascade_count) = 0;

    // Creates a GPU image for sampling outside the bindless texture table (ADR-0023 section 4,
    // 0024:T001): a 2D image, a 2D array or a cube (see SampledImageDesc), R16G16B16A16_SFLOAT with
    // `desc.mip_levels` levels. It takes no bindless slot and no material slot. A non-empty `data`
    // must be exactly sampled_image_data_bytes(desc) (every level, mip-major then layer-major);
    // it is uploaded synchronously on the render thread and the image ends in the shader-read
    // state on every level and layer. An empty `data` leaves the image uninitialised in the
    // undefined state: the caller writes it (a compute job, run_compute_job) and transitions
    // every level with the subresource-range CommandList::transition_image before sampling it.
    // The backend creates a whole-image view (a cube view for a cube) and one 2D-array view per
    // mip level; for a 3D image (desc.depth > 1) a 3D whole-image view and one 3D storage view.
    // Returns an invalid handle (and logs an error) for an invalid desc or data span (see
    // sampled_image_desc_error) or when the device does not support the format for the requested
    // usage. Release with destroy_image (deferred like every image).
    [[nodiscard]] virtual ImageHandle create_sampled_image(const SampledImageDesc& desc,
                                                           std::span<const std::byte> data) = 0;

    // Binds the device-global environment (ADR-0023 section 4): `cube` becomes the prefiltered
    // specular cube at kEnvironmentSpecularDescriptorBinding and `brdf_lookup` the split-sum BRDF
    // lookup at kEnvironmentBrdfLookupDescriptorBinding. Both must come from create_sampled_image
    // with Sampled usage (a cube image and a single-layer 2D image) and be in the shader-read
    // state before the first frame that uses them; a null handle (not valid()) restores that
    // binding's placeholder, so a null pair restores both. A non-null handle that is not usable
    // (not a live sampled image, a wrong shape) makes the whole call a no-op that logs an error.
    // Like update_lights the change is queued and takes effect at the start of
    // the next render_frame(), after every frame still executing has finished, so a frame never
    // reads a descriptor that is being rewritten; the latest call before a frame wins. Destroying
    // a bound image with destroy_image restores its placeholder the same way. The caller still
    // owns the images and destroys them.
    virtual void bind_environment(ImageHandle cube, ImageHandle brdf_lookup) = 0;

    // Replaces the environment parameter record (kEnvironmentParamsSize bytes, the layout fixed in
    // descriptor.hpp). Queued and applied at the start of the next render_frame() exactly like
    // update_lights(); the latest call before a frame wins. A size other than
    // kEnvironmentParamsSize is a programming error and throws std::runtime_error.
    virtual void update_environment(const void* data, std::size_t size) = 0;

    // Makes the environment record's diffuse coefficients come from a GPU buffer (ADR-0033 section
    // 2 amendment, 0035:T002b): `buffer` (created with BufferUsage::StorageBuffer, typically
    // written by a compute job's storage_buffer output) holds kEnvironmentDiffuseShSize bytes at
    // `offset` in the layout of the record's first kEnvironmentDiffuseShSize bytes. While it is
    // bound, every frame copies that range over the record's coefficients on the GPU, after the
    // CPU record of update_environment is applied and before any shader of the frame reads the
    // record, so the coefficients the CPU uploaded are replaced and the rest of the record is the
    // CPU's. The copy reads the buffer at that frame's start in queue order, so a later job that
    // rewrites the buffer is picked up by the next frame without another call (the job orders its
    // write after earlier frames' copies with CommandList::memory_barrier(TransferSrc,
    // ComputeWrite)). A null handle (not valid()) unbinds: the CPU coefficients apply again. A
    // non-null buffer that is not live, lacks StorageBuffer usage or is shorter than offset +
    // kEnvironmentDiffuseShSize makes the call a no-op that logs an error. Queued like
    // update_environment: it takes effect at the start of the next render_frame(); the latest call
    // before a frame wins. Destroying the bound buffer with destroy_buffer unbinds it. The caller
    // owns the buffer.
    virtual void bind_environment_diffuse(BufferHandle buffer, std::size_t offset) = 0;

    // Binds the device-global atmosphere lookups (ADR-0033 section 2, 0035:T001) at
    // kAtmosphereTransmittanceDescriptorBinding .. kAtmosphereAerialPerspectiveDescriptorBinding,
    // mirroring bind_environment exactly: every image comes from create_sampled_image with Sampled
    // usage (the first three single-layer non-cube 2D images, `aerial_perspective` a 3D image);
    // a null handle restores that binding's placeholder; a non-null handle that is not usable
    // (not a live sampled image, a wrong shape) makes the whole call a no-op that logs an error.
    // Queued and applied at the start of the next render_frame() after every frame still
    // executing has finished; the latest call before a frame wins; destroying a bound image with
    // destroy_image restores its placeholder. The images must be in ShaderReadOnly when a fragment
    // shader samples them and in ComputeShaderReadOnly when a compute shader does (bindings 10 to
    // 13 are visible to both; the ShaderReadOnly barrier covers only the fragment stage); a frame
    // that writes them with an in-frame compute dispatch transitions them back before sampling. The
    // caller still owns and destroys the images.
    virtual void bind_atmosphere(const AtmosphereImages& images) = 0;

    // Replaces the atmosphere parameter record at kAtmosphereParamsDescriptorBinding
    // (kAtmosphereParamsSize bytes, the layout fixed in descriptor.hpp; 0035:T001a), mirroring
    // update_environment exactly: queued and applied at the start of the next render_frame()
    // like update_lights(), so a frame still executing never reads a record being rewritten; the
    // latest call before a frame wins. A size other than kAtmosphereParamsSize is a programming
    // error and throws std::runtime_error.
    virtual void update_atmosphere(const void* data, std::size_t size) = 0;

    // Binds the device-global integrated fog volume (ADR-0034 section 6, 0036:T002) at
    // kFogVolumeDescriptorBinding, mirroring bind_atmosphere exactly: `volume` comes from
    // create_sampled_image with Sampled usage and is a 3D image; a null handle restores the
    // placeholder; a non-null handle that is not usable makes the call a no-op that logs an
    // error. Queued and applied at the start of the next render_frame() after every frame still
    // executing has finished; the latest call before a frame wins; destroying the bound image with
    // destroy_image restores the placeholder. The volume must be in ShaderReadOnly when a fragment
    // shader samples it and in ComputeShaderReadOnly when a compute shader does. The caller still
    // owns and destroys the image.
    virtual void bind_fog(ImageHandle volume) = 0;

    // Replaces the fog parameter record at kFogParamsDescriptorBinding (kFogParamsSize bytes,
    // 0036:T002), mirroring update_atmosphere exactly. A size other than kFogParamsSize is a
    // programming error and throws std::runtime_error.
    virtual void update_fog(const void* data, std::size_t size) = 0;

    // Replaces the terrain layer record at kTerrainParamsDescriptorBinding (kTerrainParamsSize
    // bytes, 0037:T002a), mirroring update_fog exactly. A size other than kTerrainParamsSize is a
    // programming error and throws std::runtime_error.
    virtual void update_terrain(const void* data, std::size_t size) = 0;

    // Replaces the vegetation record at kVegetationParamsDescriptorBinding (kVegetationParamsSize
    // bytes, 0038:T003), mirroring update_terrain exactly. A size other than kVegetationParamsSize
    // is a programming error and throws std::runtime_error.
    virtual void update_vegetation(const void* data, std::size_t size) = 0;

    // Runs one blocking compute submission (ADR-0023 section 4, 0024:T001a): makes the images of
    // `desc` visible to compute shaders through the dedicated set kComputeJobDescriptorSet (see
    // ComputeJobDesc), calls `record` once with a command list that accepts compute commands
    // (bind_pipeline of a compute pipeline, push_constants, dispatch, memory_barrier and the
    // transition_image overloads), submits what it recorded on the graphics queue and waits for
    // it on a private fence, exactly like texture uploads, so no frame is involved and the images
    // are idle when the call returns. The job does not transition anything itself: `record`
    // moves each subresource it uses into ComputeWrite (the storage mip) or
    // ComputeShaderReadOnly (a sampled range) before dispatching, and into its resting state
    // (ShaderReadOnly for an image a frame will sample) before returning, because the RHI tracks
    // no image state. Not re-entrant: `record` must not call run_compute_job or render_frame, and
    // the job's command list throws std::logic_error for a frame or graphics command
    // (begin_rendering, draw, vertex/index buffer binding, ...) or a graphics pipeline.
    // Returns false and logs one error, recording nothing and calling `record` never, for an
    // invalid `desc` (see compute_job_desc_error), an empty `record` or a call from inside
    // render_frame() or another job (render_frame() likewise returns false inside a job). An
    // exception thrown by `record` propagates after the job's private objects were released;
    // nothing was submitted.
    // A `desc.storage_buffer` output (0035:T001) is bound at kComputeJobStorageBufferBinding; after
    // `record` returns the backend itself appends a memory barrier from compute-shader writes to
    // every later shader read/write, transfer read and host read, so the buffer is ready for any
    // later frame or job without a caller barrier. Inside `record`, bind_compute_resources throws
    // std::logic_error (the job's set is the one `desc` describes).
    virtual bool run_compute_job(const ComputeJobDesc& desc,
                                 const std::function<void(CommandList&)>& record) = 0;

    // Orchestrates rendering a single frame:
    // 1. Acquires swapchain image.
    // 2. Begins command recording and invokes `record_commands(cmd)`.
    // 3. Submits recorded commands with frame fences and semaphores.
    // 4. Presents swapchain image.
    // Returns true on success, false if frame was skipped (e.g. zero-sized window).
    virtual bool render_frame(const std::function<void(CommandList&)>& record_commands) = 0;
};

} // namespace aurore::rhi
