#include "metal_device.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <cstring>
#include <exception>
#include <objc/runtime.h>
#include <stb_image.h>
#include <utility>

#include "metal_command_list.hpp"
#include "metal_validation.hpp"

namespace aurore::rhi {

namespace {

// Metal's limit of an argument buffer: https://developer.apple.com/metal/capabilities/
constexpr std::uint32_t kMaxBindless = 1'000'000;

Ref<MTL::Device> create_device(bool enable_validation) {
    if (enable_validation) {
        enable_metal_validation();
    }
    auto device = own(MTL::CreateSystemDefaultDevice(), "device on this Mac");
    if (!device->supportsFamily(MTL::GPUFamilyMetal4)) {
        const std::string message =
            std::string("The GPU \"") + device->name()->utf8String() + "\" has no Metal 4";
        AURORE_LOG_FATAL("RHI", "{}: the engine needs it (ADR-0051).", message);
        throw std::runtime_error(message);
    }
    return device;
}

DeviceCapabilities capabilities_of(MTL::Device& device) {
    return {.backend = "metal",
            .shader_format = ShaderFormat::MetalLibrary,
            .max_push_constant_size = kMaxPushConstantSize,
            .uniform_buffer_offset_alignment = kBufferOffsetAlignment,
            .storage_buffer_offset_alignment = kBufferOffsetAlignment,
            .max_bindless_textures = kMaxBindless,
            .max_bindless_storage_buffers = kMaxBindless,
            // Metal has no draw of several records: one call per draw (T004).
            .multi_draw_indirect = false,
            .indirect_count = false,
            .timestamps = true,
            .async_compute = false, // one queue, a second is deferred (ADR-0051 Decision 4)
            .unified_memory = device.hasUnifiedMemory(),
            .memory_budget = true,
            .hardware_ray_tracing = device.supportsFamily(MTL::GPUFamilyApple9)};
}

// Metal only honours the environment of the process's first device, so ask the device itself.
bool is_validated(MTL::Device& device) {
    return std::string_view(object_getClassName(reinterpret_cast<id>(&device)))
        .starts_with("MTLDebug");
}

bool is_window(const platform::NativeWindow& window) {
    if (window.kind == platform::NativeWindowKind::None) {
        return false;
    }
    if (window.kind != platform::NativeWindowKind::Cocoa || window.window == nullptr) {
        throw std::invalid_argument("The Metal backend can only present to a Cocoa window");
    }
    return true;
}

class ScopedFlag {
public:
    explicit ScopedFlag(bool& flag) : flag_(flag) {
        flag_ = true;
    }
    ~ScopedFlag() {
        flag_ = false;
    }
    ScopedFlag(const ScopedFlag&) = delete;
    ScopedFlag& operator=(const ScopedFlag&) = delete;
    ScopedFlag(ScopedFlag&&) = delete;
    ScopedFlag& operator=(ScopedFlag&&) = delete;

private:
    bool& flag_;
};

// The bytes of a region that Device::read_image_rgba8_sync may read, or 0.
std::size_t rgba8_bytes(const ImageDesc& image, std::uint32_t x, std::uint32_t y,
                        std::uint32_t width, std::uint32_t height) {
    constexpr std::uint64_t kMaxPixels = 4096ULL * 4096;
    constexpr ImageUsage kRequired =
        ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferSrc;
    if (image.format != Format::R8G8B8A8_SRGB || image.array_layers != 1 ||
        !has_flag(image.usage, kRequired) || width == 0 || height == 0 || x >= image.width ||
        y >= image.height || width > image.width - x || height > image.height - y ||
        std::uint64_t{width} * height > kMaxPixels) {
        return 0;
    }
    return std::size_t{width} * height * 4;
}

void require_push_constant_size(std::uint32_t size) {
    if (const char* error = push_constant_size_error(size, kMaxPushConstantSize);
        error != nullptr) {
        AURORE_LOG_ERROR("RHI", "Pipeline refused: {} ({} bytes, device limit {}).", error, size,
                         kMaxPushConstantSize);
        throw std::invalid_argument(error);
    }
}

} // namespace

std::unique_ptr<Device> Device::create(const DeviceDesc& desc) {
    return std::make_unique<MetalDevice>(desc);
}

MetalDevice::MetalDevice(const DeviceDesc& desc) : width_(desc.width), height_(desc.height) {
    const bool presents = is_window(desc.window);
    const AutoreleasePool pool;
    device_ = create_device(desc.enable_validation);
    capabilities_ = capabilities_of(*device_.get());
    queue_ = std::make_unique<MetalQueue>(*device_.get());
    residency_ = std::make_unique<MetalResidency>(*device_.get());
    queue_->add_residency(residency_->set());
    uploads_ = std::make_unique<MetalUploads>(*device_.get(), *queue_, *residency_);
    resources_ = std::make_unique<MetalResources>(*device_.get(), *queue_, *residency_, *uploads_);
    pipelines_ = std::make_unique<MetalPipelines>(*device_.get(), *resources_);
    groups_ = std::make_unique<MetalBindGroups>(*device_.get());
    timings_ = std::make_unique<MetalTimings>(*device_.get(), kFramesInFlight);
    for (Recorder& slot : slots_) {
        slot = make_recorder();
    }
    immediate_ = make_recorder();

    const bool validated = is_validated(*device_.get());
    AURORE_LOG_INFO("RHI", "Metal device \"{}\" created (Metal 4, validation={}, GPU checks {}).",
                    device_->name()->utf8String(), validated,
                    shader_validation_requested() ? "on" : "off");
    if (desc.enable_validation && !validated) {
        AURORE_LOG_WARN("RHI", "Metal validation is off: AppKit made a Metal device with the "
                               "window. Start the process with MTL_DEBUG_LAYER=1 to turn it on.");
    }
    const DeviceCapabilities& caps = capabilities_;
    const MemoryBudget budget = memory_budget();
    AURORE_LOG_INFO("RHI",
                    "Capabilities: backend={} shader={} frames={} push_bytes={} "
                    "uniform_alignment={} storage_alignment={} bindless_textures={} "
                    "bindless_storage_buffers={} multi_draw_indirect={} indirect_count={} "
                    "timestamps={} async_compute={} unified_memory={} hardware_ray_tracing={} "
                    "memory_budget={} usage_bytes={} budget_bytes={}",
                    caps.backend, shader_format_name(caps.shader_format), frames_in_flight(),
                    caps.max_push_constant_size, caps.uniform_buffer_offset_alignment,
                    caps.storage_buffer_offset_alignment, caps.max_bindless_textures,
                    caps.max_bindless_storage_buffers, caps.multi_draw_indirect,
                    caps.indirect_count, caps.timestamps, caps.async_compute, caps.unified_memory,
                    caps.hardware_ray_tracing, caps.memory_budget, budget.usage_bytes,
                    budget.budget_bytes);

    // Last, so that a failure above leaves the window untouched.
    if (presents) {
        surface_ =
            std::make_unique<MetalSurface>(desc.window.window, *device_.get(), width_, height_);
        queue_->add_residency(*surface_->layer().residencySet());
    }
}

MetalDevice::~MetalDevice() {
    const AutoreleasePool pool;
    try {
        wait_idle();
    } catch (const std::exception& error) {
        // A lost device runs nothing any more, so everything can go.
        AURORE_LOG_ERROR("RHI", "The last GPU work did not finish: {}", error.what());
    }
    if (surface_) {
        queue_->remove_residency(*surface_->layer().residencySet());
    }
    AURORE_LOG_INFO("RHI", "Metal device destroyed.");
}

MetalDevice::Recorder MetalDevice::make_recorder() const {
    return {.allocator = own(device_->newCommandAllocator(), "command allocator"),
            .commands = own(device_->newCommandBuffer(), "command buffer"),
            .arguments = std::make_unique<MetalArguments>(*device_.get(), *residency_)};
}

void MetalDevice::record_list(Recorder& recorder, std::optional<MetalFrame> frame,
                              const std::function<void(CommandList&)>& record) {
    recorder.arguments->begin();
    MetalBarriers barriers = barriers_;
    {
        MetalCommandList list(*recorder.commands.get(),
                              {.resources = *resources_,
                               .pipelines = *pipelines_,
                               .groups = *groups_,
                               .arguments = *recorder.arguments,
                               .barriers = barriers},
                              frame);
        const ScopedFlag recording(recording_);
        record(list);
    }
    barriers_ = barriers;
}

std::span<const GpuPassTiming> MetalDevice::gpu_timings() {
    const AutoreleasePool pool;
    return timings_->collect(queue_->completed());
}

MemoryBudget MetalDevice::memory_budget() const {
    return {.usage_bytes = device_->currentAllocatedSize(),
            .budget_bytes = device_->recommendedMaxWorkingSetSize()};
}

void MetalDevice::submit(Recorder& recorder, const CA::MetalDrawable* drawable) {
    uploads_->flush();
    residency_->commit();
    const MTL4::CommandBuffer* const commands = recorder.commands.get();
    recorder.value = queue_->submit({&commands, 1}, drawable);
    resources_->submitted(recorder.value);
    if (drawable != nullptr) {
        timings_->submitted(recorder.value);
    }
}

void MetalDevice::run(const std::function<void(MTL4::CommandBuffer&)>& record) {
    begin_recording(*device_.get(), *immediate_.allocator.get(), immediate_.commands);
    std::exception_ptr failure;
    try {
        record(*immediate_.commands.get());
    } catch (...) {
        failure = std::current_exception();
    }
    immediate_.commands->endCommandBuffer();
    if (failure) {
        std::rethrow_exception(failure);
    }
    submit(immediate_, nullptr);
    queue_->wait(immediate_.value);
    resources_->collect(immediate_.value);
    uploads_->release(immediate_.value);
}

void MetalDevice::wait_idle() {
    const AutoreleasePool pool;
    // The pending uploads run too: what is freed below may be named by one.
    uploads_->flush();
    queue_->wait_idle();
    // An open frame may still name what was destroyed.
    if (!recording_) {
        resources_->collect_all();
        uploads_->release(queue_->completed());
    }
}

void MetalDevice::resize_swapchain(int width, int height) {
    width_ = width;
    height_ = height;
    if (surface_ && width > 0 && height > 0) {
        surface_->resize(width, height);
    }
}

bool MetalDevice::render_frame(const std::function<void(CommandList&)>& record_commands) {
    if (recording_) {
        AURORE_LOG_ERROR("RHI", "render_frame: not allowed while a frame or a job is recording.");
        return false;
    }
    queue_->require_alive();
    if (!surface_ || width_ <= 0 || height_ <= 0) {
        return false;
    }
    const AutoreleasePool pool;
    Recorder& slot = slots_.at(slot_);
    queue_->wait(slot.value);
    const std::uint64_t completed = queue_->completed();
    resources_->collect(completed);
    uploads_->release(completed);
    static_cast<void>(timings_->collect(completed)); // before the slot is used again

    // Waits for the display. No drawable within a second: skip the frame.
    CA::MetalDrawable* const drawable = surface_->layer().nextDrawable();
    if (drawable == nullptr) {
        return false;
    }

    // Nothing of a failed recording is submitted: a black frame takes its place, so the drawable is
    // presented and the uploads still run (ADR-0043 Decision 7).
    std::exception_ptr failure;
    try {
        record_frame(slot, *drawable->texture(), record_commands);
    } catch (...) {
        failure = std::current_exception();
    }
    const std::uint32_t next = (slot_ + 1) % kFramesInFlight;
    if (failure) {
        AURORE_LOG_ERROR("RHI", "render_frame: recording failed; an empty frame is presented.");
        try {
            record_frame(slot, *drawable->texture(), {});
            submit(slot, drawable);
        } catch (const std::exception& error) {
            // The caller's exception is the one to report. A lost device also fails the next frame.
            AURORE_LOG_ERROR("RHI", "render_frame: the empty frame failed too: {}", error.what());
        }
        slot_ = next;
        std::rethrow_exception(failure);
    }
    submit(slot, drawable);
    slot_ = next;
    return true;
}

void MetalDevice::record_frame(Recorder& recorder, MTL::Texture& target,
                               const std::function<void(CommandList&)>& record_commands) {
    begin_recording(*device_.get(), *recorder.allocator.get(), recorder.commands);
    std::exception_ptr failure;
    try {
        timings_->begin_frame(slot_);
        record_list(recorder, MetalFrame{.target = target, .timings = *timings_, .slot = slot_},
                    [&record_commands](CommandList& list) {
                        const ScopedLabel frame(list, "GPU frame");
                        if (record_commands) {
                            record_commands(list);
                        } else {
                            const std::array<float, 4> black{0.0F, 0.0F, 0.0F, 1.0F};
                            list.begin_rendering(black.data(), {}, 1.0F, {}, {});
                            list.end_rendering();
                        }
                    });
    } catch (...) {
        failure = std::current_exception();
    }
    // Also after a failure, which the next recording into this command buffer needs.
    recorder.commands->endCommandBuffer();
    if (failure) {
        std::rethrow_exception(failure);
    }
}

bool MetalDevice::run_compute_job(const std::function<void(CommandList&)>& record) {
    if (recording_) {
        AURORE_LOG_ERROR("RHI",
                         "run_compute_job: not allowed while a frame or another job is recording.");
        return false;
    }
    if (!record) {
        AURORE_LOG_ERROR("RHI", "run_compute_job: the record callback is empty.");
        return false;
    }
    queue_->require_alive();
    const AutoreleasePool pool;
    run([&](MTL4::CommandBuffer&) { record_list(immediate_, std::nullopt, record); });
    barriers_.add_full(); // the caller needs none to use the results
    return true;
}

BufferHandle MetalDevice::create_buffer(const BufferDesc& desc) {
    const AutoreleasePool pool;
    return resources_->create_buffer(desc);
}

void MetalDevice::destroy_buffer(BufferHandle buffer) {
    resources_->destroy(buffer);
}

void MetalDevice::upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                                     std::size_t size) {
    const AutoreleasePool pool;
    resources_->upload_buffer(buffer, offset, data, size);
}

ImageHandle MetalDevice::create_image(const ImageDesc& desc) {
    const AutoreleasePool pool;
    return resources_->create_image(desc);
}

void MetalDevice::destroy_image(ImageHandle image) {
    resources_->destroy(image);
}

MemoryRequirements MetalDevice::memory_requirements(const ImageDesc& desc) const {
    const AutoreleasePool pool;
    return resources_->memory_requirements(desc);
}

MemoryRequirements MetalDevice::memory_requirements(const BufferDesc& desc) const {
    return resources_->memory_requirements(desc);
}

MemoryHandle MetalDevice::create_memory(const MemoryRequirements& requirements) {
    const AutoreleasePool pool;
    return resources_->create_memory(requirements);
}

void MetalDevice::destroy_memory(MemoryHandle memory) {
    resources_->destroy(memory);
}

ImageHandle MetalDevice::create_placed_image(const ImageDesc& desc, MemoryHandle memory,
                                             std::uint64_t offset) {
    const AutoreleasePool pool;
    return resources_->create_placed_image(desc, {.memory = memory, .offset = offset});
}

BufferHandle MetalDevice::create_placed_buffer(const BufferDesc& desc, MemoryHandle memory,
                                               std::uint64_t offset) {
    const AutoreleasePool pool;
    return resources_->create_placed_buffer(desc, {.memory = memory, .offset = offset});
}

void MetalDevice::read_back(const MetalImage& image, MTL::Origin origin, MTL::Size size,
                            std::span<std::byte> texels) {
    const AutoreleasePool pool;
    queue_->require_alive();
    const auto staging =
        own(device_->newBuffer(texels.size(), MTL::ResourceStorageModeShared), "readback buffer");
    residency_->add(staging.get());
    run([&](MTL4::CommandBuffer& commands) {
        MTL4::ComputeCommandEncoder& copy = *commands.computeCommandEncoder();
        copy.barrierAfterQueueStages(MTL::StageAll, MTL::StageBlit, MTL4::VisibilityOptionDevice);
        copy.copyFromTexture(image.texture.get(), 0, 0, origin, size, staging.get(), 0,
                             texels.size() / size.height, texels.size());
        copy.endEncoding();
    });
    std::memcpy(texels.data(), staging->contents(), texels.size());
    residency_->remove(staging.get());
}

std::optional<std::array<std::uint32_t, 2>>
MetalDevice::read_image_pixel_uint2_sync(ImageHandle image, std::uint32_t x, std::uint32_t y) {
    const MetalImage* const source = resources_->find(image);
    if (recording_ || source == nullptr || source->desc.format != Format::R32G32_UINT ||
        source->desc.array_layers != 1 ||
        !has_flag(source->desc.usage, ImageUsage::ColorAttachment | ImageUsage::TransferSrc) ||
        x >= source->desc.width || y >= source->desc.height) {
        return std::nullopt;
    }
    std::array<std::uint32_t, 2> words{};
    read_back(*source, MTL::Origin(x, y, 0), MTL::Size(1, 1, 1),
              std::as_writable_bytes(std::span(words)));
    return words;
}

std::optional<std::vector<std::uint8_t>>
MetalDevice::read_image_rgba8_sync(ImageHandle image, std::uint32_t x, std::uint32_t y,
                                   std::uint32_t width, std::uint32_t height) {
    const MetalImage* const source = resources_->find(image);
    if (recording_ || source == nullptr || source->mip_levels != 1 || source->depth != 1) {
        return std::nullopt;
    }
    const std::size_t size = rgba8_bytes(source->desc, x, y, width, height);
    if (size == 0) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> pixels(size);
    read_back(*source, MTL::Origin(x, y, 0), MTL::Size(width, height, 1),
              std::as_writable_bytes(std::span(pixels)));
    return pixels;
}

Texture MetalDevice::make_texture(const char* caller, const TextureDesc& desc, std::size_t bytes) {
    if (const char* error = texture_desc_error(desc, bytes); error != nullptr) {
        AURORE_LOG_ERROR("RHI", "{}: {}.", caller, error);
        return {};
    }
    if (resources_->textures().members().free_count() == 0) {
        AURORE_LOG_ERROR("RHI", "create_texture: all {} bindless texture slots are in use.",
                         resources_->textures().members().capacity());
        return {};
    }
    const AutoreleasePool pool;
    return resources_->begin_texture(desc);
}

Texture MetalDevice::create_texture(const TextureDesc& desc, std::span<const std::byte> pixels) {
    const Texture texture = make_texture("create_texture", desc, pixels.size());
    if (!texture.valid()) {
        return texture;
    }
    std::exception_ptr failure;
    try {
        upload_texture_rows(texture, 0, pixels);
    } catch (...) {
        failure = std::current_exception();
    }
    if (failure) {
        destroy_texture(texture);
        std::rethrow_exception(failure);
    }
    AURORE_LOG_INFO("RHI", "Created texture ({}x{}, {} mip level(s), {}) in bindless slot {}.",
                    desc.width, desc.height, texture_mip_levels(desc),
                    desc.format == Format::R8G8B8A8_SRGB ? "sRGB" : "UNORM",
                    texture.bindless_index);
    return texture;
}

Texture MetalDevice::begin_texture(const TextureDesc& desc) {
    return make_texture("begin_texture", desc, std::size_t{desc.width} * desc.height * 4);
}

void MetalDevice::upload_texture_rows(Texture texture, std::uint32_t first_row,
                                      std::span<const std::byte> pixels) {
    const AutoreleasePool pool;
    resources_->upload_texture_rows(texture.image, first_row, pixels);
}

Texture MetalDevice::create_texture_from_file(const std::filesystem::path& path) {
    int width = 0;
    int height = 0;
    int source_channels = 0;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load(core::to_utf8(path).c_str(), &width, &height, &source_channels, STBI_rgb_alpha),
        &stbi_image_free);
    if (pixels == nullptr) {
        AURORE_LOG_FATAL("RHI", "Failed to load texture '{}': {}", core::to_utf8(path),
                         stbi_failure_reason());
        return {};
    }
    const TextureDesc desc{.width = static_cast<std::uint32_t>(width),
                           .height = static_cast<std::uint32_t>(height)};
    const Texture texture = create_texture(
        desc, std::as_bytes(std::span(pixels.get(), std::size_t{desc.width} * desc.height * 4)));
    if (texture.valid()) {
        AURORE_LOG_INFO("RHI", "Loaded texture '{}' ({}x{}) into bindless slot {}.",
                        core::to_utf8(path), width, height, texture.bindless_index);
    }
    return texture;
}

void MetalDevice::destroy_texture(Texture texture) {
    resources_->destroy(texture);
}

// A destroyed texture keeps its slot until the GPU has finished with it.
std::uint32_t MetalDevice::free_texture_slots() const noexcept {
    return resources_->textures().members().free_count();
}

ImageHandle MetalDevice::create_sampled_image(const SampledImageDesc& desc,
                                              std::span<const std::byte> data) {
    if (const char* error = sampled_image_desc_error(desc, data.size()); error != nullptr) {
        AURORE_LOG_ERROR("RHI", "create_sampled_image: {}.", error);
        return {};
    }
    const AutoreleasePool pool;
    const ImageHandle image = resources_->create_sampled_image(desc, data);
    AURORE_LOG_INFO("RHI",
                    "Created sampled image ({}x{}x{}, {} layer(s){}, {} mip level(s), {} B "
                    "of initial data).",
                    desc.width, desc.height, desc.depth, desc.array_layers,
                    desc.cube ? ", cube" : "", desc.mip_levels, data.size());
    return image;
}

PipelineHandle MetalDevice::create_graphics_pipeline(const GraphicsPipelineDesc& desc) {
    require_push_constant_size(desc.push_constant_size);
    const AutoreleasePool pool;
    return pipelines_->create(desc);
}

PipelineHandle MetalDevice::create_compute_pipeline(const ComputePipelineDesc& desc) {
    require_push_constant_size(desc.push_constant_size);
    const AutoreleasePool pool;
    return pipelines_->create(desc);
}

void MetalDevice::destroy_pipeline(PipelineHandle pipeline) {
    pipelines_->destroy(pipeline);
}

} // namespace aurore::rhi
