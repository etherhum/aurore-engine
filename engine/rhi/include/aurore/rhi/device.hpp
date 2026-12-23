#pragma once

#include <aurore/platform/native_window.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/error.hpp>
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
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// Winspool defines this name as an ANSI/Unicode function macro.
#ifdef DeviceCapabilities
#undef DeviceCapabilities
#endif

namespace aurore::rhi {

// Hardware support, not a promise that every optional command is exposed by the RHI.
// Alignments and sizes are in bytes. Bindless limits count individual descriptors.
struct DeviceCapabilities {
    std::string_view backend = "unknown";
    ShaderFormat shader_format = ShaderFormat::Unknown;
    std::uint32_t max_push_constant_size = 0;
    std::size_t uniform_buffer_offset_alignment = 1;
    std::size_t storage_buffer_offset_alignment = 1;
    std::uint32_t max_bindless_textures = 0;
    std::uint32_t max_bindless_storage_buffers = 0;
    bool multi_draw_indirect = false;
    bool indirect_count = false;
    bool timestamps = false;
    // A second queue that runs compute work beside the graphics queue
    // (CommandList::async_compute). Buffers and images with ImageUsage::Storage may be used on
    // both; any other image belongs to the graphics queue.
    bool async_compute = false;
    bool unified_memory = false;
    bool memory_budget = false;
    bool hardware_ray_tracing = false;
};

// The log category of every message of the graphics API's validation, on each backend.
inline constexpr const char* kValidationLogCategory = "GpuValidation";

// Aggregate device-local heaps. Estimates when the driver has no budget reporting.
struct MemoryBudget {
    std::uint64_t usage_bytes = 0;
    std::uint64_t budget_bytes = 0;
};

inline void validate_buffer_upload(std::size_t capacity, std::size_t offset, const void* data,
                                   std::size_t size) {
    if (offset > capacity || size > capacity - offset) {
        throw std::out_of_range("upload_buffer_data: range exceeds buffer size");
    }
    if (size != 0 && data == nullptr) {
        throw std::invalid_argument("upload_buffer_data: null source");
    }
}

// `window` is borrowed (ADR-0047 Decision 2): the device makes its presentation surface from
// it and destroys that surface before it returns from its destructor, so the platform Window
// must outlive the device. No window (kind None) means a device without a swapchain. A window
// kind the backend cannot present to is rejected with std::invalid_argument. The size is the
// window's drawable size in pixels (platform::Window::pixel_size()).
// `enable_validation` asks for the validation layer of the backend's API; its messages reach the
// engine log under kValidationLogCategory, whatever the API.
struct DeviceDesc {
    platform::NativeWindow window;
    int width = 1280;
    int height = 720;
    bool enable_validation = true;
};

struct GpuPassTiming {
    std::string name;
    std::optional<double> milliseconds;
};

// The abstract device (ADR-0003, backend-free): resources, pipelines and frame orchestration.
class Device {
public:
    virtual ~Device() = default;

    // Stable for the device lifetime. A frame ring needs at least one slot.
    [[nodiscard]] virtual const DeviceCapabilities& capabilities() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t frames_in_flight() const noexcept = 0;
    [[nodiscard]] virtual MemoryBudget memory_budget() const = 0;

    // Poll on the frame thread before render_frame. The most recent completed
    // submission supplies the names in recording order. An absent duration
    // means timestamps were unavailable. Consume the span before the next poll
    // or frame. Backends without profiling return an empty span.
    [[nodiscard]] virtual std::span<const GpuPassTiming> gpu_timings() {
        return {};
    }

    // Creates the platform's backend implementation.
    static std::unique_ptr<Device> create(const DeviceDesc& desc);

    // Waits for all pending GPU work to finish.
    virtual void wait_idle() = 0;

    // Resizes the swapchain to the window's new drawable size in pixels.
    virtual void resize_swapchain(int width, int height) = 0;

    // Buffer lifecycle.
    virtual BufferHandle create_buffer(const BufferDesc& desc) = 0;
    virtual void destroy_buffer(BufferHandle buffer) = 0;

    // Image lifecycle.
    virtual ImageHandle create_image(const ImageDesc& desc) = 0;
    virtual void destroy_image(ImageHandle image) = 0;

    // Device-local memory that resources with disjoint lifetimes share (ADR-0044 Decision 1). The
    // caller orders a resource's first use after the last use of what it overlaps, with a
    // AliasingBarrier and, for an image, a barrier that discards. Placed resources are released
    // with destroy_image and destroy_buffer, before their memory. Creation throws for a range
    // outside the block or a memory type the resource does not take.
    [[nodiscard]] virtual MemoryRequirements memory_requirements(const ImageDesc& desc) const = 0;
    [[nodiscard]] virtual MemoryRequirements memory_requirements(const BufferDesc& desc) const = 0;
    virtual MemoryHandle create_memory(const MemoryRequirements& requirements) = 0;
    virtual void destroy_memory(MemoryHandle memory) = 0;
    virtual ImageHandle create_placed_image(const ImageDesc& desc, MemoryHandle memory,
                                            std::uint64_t offset) = 0;
    virtual BufferHandle create_placed_buffer(const BufferDesc& desc, MemoryHandle memory,
                                              std::uint64_t offset) = 0;

    // ADR-0017's bounded synchronous readback. Requires a live, single-layer
    // R32G32_UINT image with ColorAttachment|TransferSrc usage resting in
    // ColorAttachmentWrite, outside render_frame recording on the render
    // thread. The backend restores that state and returns both raw words
    // after the GPU copy completes and host visibility/invalidation.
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

    // Compute pipeline (pipeline.hpp). Released with destroy_pipeline: a PipelineHandle does not
    // say which kind it names.
    virtual PipelineHandle create_compute_pipeline(const ComputePipelineDesc& desc) = 0;

    // Copies `data` before returning; every later frame, compute job and readback sees it. A
    // CpuToGpu buffer is written at once, so a frame still executing must not be reading the range;
    // for any other buffer the write comes after all GPU work submitted before this call.
    // A live buffer accepts an empty range at its end. Invalid ranges throw std::out_of_range.
    virtual void upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                                    std::size_t size) = 0;

    // Loads a 2D image file (UTF-8 path), uploads it and registers it in the bindless texture
    // table. Returns an invalid Texture (see Texture::valid()) on failure.
    virtual Texture create_texture_from_file(const std::filesystem::path& path) = 0;
    // Creates a 2D RGBA8 texture from caller-supplied pixels (tightly packed,
    // width * height * 4 bytes, rows top-down) and registers it in the bindless
    // descriptor set (ADR-0021 section 3). `desc.format` selects the colour-space
    // role (R8G8B8A8_SRGB colour / R8G8B8A8_UNORM linear data); `desc.generate_mips`
    // builds the full mip chain. Render thread only: the pixels are copied before the
    // call returns and every later frame, compute job and readback sees the texture.
    // Returns an invalid Texture (and logs an error) for an invalid desc or pixel
    // span (see texture_desc_error), when the backend cannot generate mips for the
    // format, or when the bindless texture capacity is exhausted. Release with
    // destroy_texture.
    [[nodiscard]] virtual Texture create_texture(const TextureDesc& desc,
                                                 std::span<const std::byte> pixels) = 0;
    // create_texture in parts, so that a large texture can be spread over frames (ADR-0045
    // Decision 4): the same description, result and refusals, but no pixels yet. The texture takes
    // its slot at once and must not be sampled before upload_texture_rows has given it every row.
    // destroy_texture may end it at any point.
    [[nodiscard]] virtual Texture begin_texture(const TextureDesc& desc) = 0;
    // Copies whole rows of the largest level, top-down and in order: `first_row` is the number of
    // rows given so far. The last row builds the mip chain and makes the texture ready for every
    // later frame, compute job and readback. Render thread only; the pixels are copied before the
    // call returns. Throws std::invalid_argument for a texture begin_texture did not make, rows out
    // of order or beyond the texture, or a partial row.
    virtual void upload_texture_rows(Texture texture, std::uint32_t first_row,
                                     std::span<const std::byte> pixels) = 0;
    // Frees the bindless descriptor slot and destroys the underlying image.
    virtual void destroy_texture(Texture texture) = 0;

    // The slots of the bindless texture table that are still free (ADR-0022 section 3): capacity
    // minus the slots in use, where a destroyed texture's slot counts as in use until the deferred
    // destruction frees it, exactly as allocation sees it. The asset layer uses it to keep a
    // reserve for the scene when it loads transient preview assets.
    [[nodiscard]] virtual std::uint32_t free_texture_slots() const noexcept = 0;

    // Creates a GPU image for sampling outside the bindless texture table (ADR-0023 section 4):
    // a 2D image, a 2D array or a cube (see SampledImageDesc), R16G16B16A16_SFLOAT with
    // `desc.mip_levels` levels. It takes no bindless slot. A non-empty `data`
    // must be exactly sampled_image_data_bytes(desc) (every level, mip-major then layer-major);
    // it is copied before the call returns (render thread only) and every later frame, compute job
    // and readback finds the image in the shader-read state on every level and layer. An empty
    // `data` leaves the image uninitialised in the undefined state: the caller writes it (a compute
    // job, run_compute_job) and transitions every level with the subresource-range
    // CommandList::transition_image before sampling it. The backend creates a whole-image view (a
    // cube view for a cube) and one 2D-array view per mip level; for a 3D image (desc.depth > 1) a
    // 3D whole-image view and one 3D storage view. Returns an invalid handle (and logs an error)
    // for an invalid desc or data span (see sampled_image_desc_error) or when the device does not
    // support the format for the requested usage. Release with destroy_image (deferred like every
    // image).
    [[nodiscard]] virtual ImageHandle create_sampled_image(const SampledImageDesc& desc,
                                                           std::span<const std::byte> data) = 0;

    // Runs one blocking compute submission (ADR-0023 section 4): calls `record` once with a command
    // list that accepts compute commands (bind_pipeline of a compute pipeline, bind_group,
    // push_constants, dispatch, memory_barrier and the transition_image overloads), submits what it
    // recorded on the graphics queue and waits for it, so no frame is involved and the resources
    // are idle when the call returns. A chain of passes belongs in one job, with a barrier or a
    // transition between a pass and the next that reads its output. The RHI tracks no image state:
    // `record` moves each subresource it uses into ComputeWrite or ComputeShaderReadOnly before
    // dispatching, and into its resting state (ShaderReadOnly for an image a frame will sample)
    // before returning. After `record` the backend itself appends a memory barrier from
    // compute-shader writes to every later shader read or write, transfer read and host read, so
    // a buffer the job wrote is ready for any later frame or job.
    // Not re-entrant: `record` must not call run_compute_job or render_frame, and the job's command
    // list throws std::logic_error for a frame or graphics command (begin_rendering, draw, ...) or
    // a graphics pipeline. Returns false and logs one error, calling `record` never, for an empty
    // `record` or a call from inside render_frame() or another job (render_frame() likewise returns
    // false inside a job). An exception thrown by `record` propagates with nothing submitted.
    virtual bool run_compute_job(const std::function<void(CommandList&)>& record) = 0;

    // Orchestrates rendering a single frame:
    // 1. Acquires swapchain image.
    // 2. Begins command recording and invokes `record_commands(cmd)`.
    // 3. Submits recorded commands with frame fences and semaphores.
    // 4. Presents swapchain image.
    // Returns true on success, false if frame was skipped (e.g. zero-sized window).
    // An exception thrown by `record_commands` propagates and the device stays usable: none of the
    // recorded commands run (an empty frame is presented, queued uploads still reach the GPU), so a
    // caller that tracks image states across frames restores what it changed. Throws
    // DeviceLostError (error.hpp) when the device is lost, and on every later call.
    virtual bool render_frame(const std::function<void(CommandList&)>& record_commands) = 0;
};

} // namespace aurore::rhi
