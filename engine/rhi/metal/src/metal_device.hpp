#pragma once

#include <aurore/rhi/device.hpp>

#include <array>
#include <memory>

#include "metal_arguments.hpp"
#include "metal_barriers.hpp"
#include "metal_bind_groups.hpp"
#include "metal_pipelines.hpp"
#include "metal_queue.hpp"
#include "metal_residency.hpp"
#include "metal_resources.hpp"
#include "metal_surface.hpp"
#include "metal_timings.hpp"
#include "metal_uploads.hpp"

namespace aurore::rhi {

struct MetalFrame;

// The device of the Metal backend (ADR-0051).
class MetalDevice final : public Device {
public:
    static constexpr std::uint32_t kFramesInFlight = 2;

    explicit MetalDevice(const DeviceDesc& desc);
    ~MetalDevice() override;
    MetalDevice(const MetalDevice&) = delete;
    MetalDevice& operator=(const MetalDevice&) = delete;
    MetalDevice(MetalDevice&&) = delete;
    MetalDevice& operator=(MetalDevice&&) = delete;

    [[nodiscard]] const DeviceCapabilities& capabilities() const noexcept override {
        return capabilities_;
    }
    [[nodiscard]] std::uint32_t frames_in_flight() const noexcept override {
        return kFramesInFlight;
    }
    [[nodiscard]] MemoryBudget memory_budget() const override;
    [[nodiscard]] std::span<const GpuPassTiming> gpu_timings() override;

    void wait_idle() override;
    void resize_swapchain(int width, int height) override;
    bool render_frame(const std::function<void(CommandList&)>& record_commands) override;
    bool run_compute_job(const std::function<void(CommandList&)>& record) override;

    BufferHandle create_buffer(const BufferDesc& desc) override;
    void destroy_buffer(BufferHandle buffer) override;
    void upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                            std::size_t size) override;
    ImageHandle create_image(const ImageDesc& desc) override;
    void destroy_image(ImageHandle image) override;

    [[nodiscard]] MemoryRequirements memory_requirements(const ImageDesc& desc) const override;
    [[nodiscard]] MemoryRequirements memory_requirements(const BufferDesc& desc) const override;
    MemoryHandle create_memory(const MemoryRequirements& requirements) override;
    void destroy_memory(MemoryHandle memory) override;
    ImageHandle create_placed_image(const ImageDesc& desc, MemoryHandle memory,
                                    std::uint64_t offset) override;
    BufferHandle create_placed_buffer(const BufferDesc& desc, MemoryHandle memory,
                                      std::uint64_t offset) override;

    [[nodiscard]] std::optional<std::array<std::uint32_t, 2>>
    read_image_pixel_uint2_sync(ImageHandle image, std::uint32_t x, std::uint32_t y) override;
    [[nodiscard]] std::optional<std::vector<std::uint8_t>>
    read_image_rgba8_sync(ImageHandle image, std::uint32_t x, std::uint32_t y, std::uint32_t width,
                          std::uint32_t height) override;

    PipelineHandle create_graphics_pipeline(const GraphicsPipelineDesc& desc) override;
    PipelineHandle create_compute_pipeline(const ComputePipelineDesc& desc) override;
    void destroy_pipeline(PipelineHandle pipeline) override;

    Texture create_texture_from_file(const std::filesystem::path& path) override;
    Texture create_texture(const TextureDesc& desc, std::span<const std::byte> pixels) override;
    Texture begin_texture(const TextureDesc& desc) override;
    void upload_texture_rows(Texture texture, std::uint32_t first_row,
                             std::span<const std::byte> pixels) override;
    void destroy_texture(Texture texture) override;
    [[nodiscard]] std::uint32_t free_texture_slots() const noexcept override;
    [[nodiscard]] ImageHandle create_sampled_image(const SampledImageDesc& desc,
                                                   std::span<const std::byte> data) override;

    // For the backend's own tests.
    [[nodiscard]] MTL::Device& handle() const {
        return *device_.get();
    }
    [[nodiscard]] MetalQueue& queue() {
        return *queue_;
    }
    [[nodiscard]] MetalResources& resources() {
        return *resources_;
    }
    [[nodiscard]] const MetalPipelines& pipelines() const {
        return *pipelines_;
    }
    [[nodiscard]] MetalResidency& residency() {
        return *residency_;
    }
    // Submits `record` after the pending uploads and waits for it. Not while a frame or a job is
    // recording, which may still name what this frees. Nothing is submitted if `record` throws.
    void run(const std::function<void(MTL4::CommandBuffer&)>& record);

private:
    // One recorder: an allocator may only be reused once the GPU finished its last submission.
    struct Recorder {
        Ref<MTL4::CommandAllocator> allocator;
        Ref<MTL4::CommandBuffer> commands;
        std::unique_ptr<MetalArguments> arguments;
        std::uint64_t value = 0; // of its last submission
    };

    [[nodiscard]] Recorder make_recorder() const;
    // Records with a command list, whose barriers count only if `record` succeeds.
    void record_list(Recorder& recorder, std::optional<MetalFrame> frame,
                     const std::function<void(CommandList&)>& record);
    // Records `target`'s frame. Without a callback, a black one.
    void record_frame(Recorder& recorder, MTL::Texture& target,
                      const std::function<void(CommandList&)>& record_commands);
    // Submits the recorder's commands after the pending uploads.
    void submit(Recorder& recorder, const CA::MetalDrawable* drawable);
    // An empty Texture, and one error in the log, when `desc` is wrong or every slot is taken.
    [[nodiscard]] Texture make_texture(const char* caller, const TextureDesc& desc,
                                       std::size_t bytes);
    // A region of the first level of a single-layer image, tightly packed.
    void read_back(const MetalImage& image, MTL::Origin origin, MTL::Size size,
                   std::span<std::byte> texels);

    Ref<MTL::Device> device_;
    DeviceCapabilities capabilities_;
    std::unique_ptr<MetalQueue> queue_;
    std::unique_ptr<MetalResidency> residency_;
    std::unique_ptr<MetalUploads> uploads_;
    std::unique_ptr<MetalResources> resources_;
    std::unique_ptr<MetalPipelines> pipelines_;
    std::unique_ptr<MetalBindGroups> groups_;
    std::unique_ptr<MetalTimings> timings_;
    MetalBarriers barriers_;                // of the work recorded so far
    std::unique_ptr<MetalSurface> surface_; // null without a window
    std::array<Recorder, kFramesInFlight> slots_;
    std::uint32_t slot_ = 0;
    Recorder immediate_;
    int width_ = 0;
    int height_ = 0;
    bool recording_ = false; // a frame or a compute job
};

} // namespace aurore::rhi
