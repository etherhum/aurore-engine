#include "metal_device.hpp"

#include <aurore/core/logging.hpp>

#include <cstring>
#include <exception>
#include <limits>
#include <objc/runtime.h>
#include <utility>

#include "metal_command_list.hpp"
#include "metal_validation.hpp"

namespace aurore::rhi {

namespace {

// The push constants go through the frame's ring, which has no limit of its own. This is what
// Vulkan 1.4 guarantees, so a pipeline made on a Mac is not refused on Windows.
constexpr std::uint32_t kMaxPushConstantSize = 256;
// The largest alignment of a shader type in a buffer (float4).
constexpr std::size_t kBufferOffsetAlignment = 16;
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
            .async_compute = false, // one queue until M49 (ADR-0051 Decision 4)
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
    resources_ = std::make_unique<MetalResources>(*device_.get());
    queue_->add_residency(resources_->residency());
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
            .uploads = own(device_->newCommandBuffer(), "command buffer")};
}

MemoryBudget MetalDevice::memory_budget() const {
    return {.usage_bytes = device_->currentAllocatedSize(),
            .budget_bytes = device_->recommendedMaxWorkingSetSize()};
}

void MetalDevice::submit(Recorder& recorder, const CA::MetalDrawable* drawable) {
    const std::uint64_t value = queue_->submitted() + 1;
    std::array<const MTL4::CommandBuffer*, 2> commands{};
    std::size_t count = 0;
    if (resources_->has_uploads()) {
        recorder.uploads->beginCommandBuffer(recorder.allocator.get());
        resources_->record_uploads(*recorder.uploads.get(), value);
        recorder.uploads->endCommandBuffer();
        commands.at(count++) = recorder.uploads.get();
    }
    commands.at(count++) = recorder.commands.get();
    resources_->commit_residency();
    recorder.value = queue_->submit({commands.data(), count}, drawable);
}

void MetalDevice::submit_and_wait(const std::function<void(MTL4::CommandBuffer&)>& record) {
    immediate_.allocator->reset();
    immediate_.commands->beginCommandBuffer(immediate_.allocator.get());
    record(*immediate_.commands.get());
    immediate_.commands->endCommandBuffer();
    submit(immediate_, nullptr);
    queue_->wait(immediate_.value);
}

void MetalDevice::wait_idle() {
    const AutoreleasePool pool;
    if (recording_) {
        // The open frame may name the pending uploads and what was destroyed: both wait for it.
        queue_->wait_idle();
        return;
    }
    queue_->require_alive();
    // The pending uploads run too: what is freed below may be named by one.
    if (resources_->has_uploads()) {
        submit_and_wait([](MTL4::CommandBuffer&) {});
    }
    queue_->wait_idle();
    resources_->collect(std::numeric_limits<std::uint64_t>::max());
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
        AURORE_LOG_ERROR("RHI", "render_frame: not allowed while a frame is recording.");
        return false;
    }
    queue_->require_alive();
    if (!surface_ || width_ <= 0 || height_ <= 0) {
        return false;
    }
    const AutoreleasePool pool;
    Recorder& slot = slots_.at(slot_);
    queue_->wait(slot.value);
    resources_->collect(queue_->completed());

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
    recorder.allocator->reset();
    recorder.commands->beginCommandBuffer(recorder.allocator.get());
    std::exception_ptr failure;
    try {
        MetalCommandList list(*recorder.commands.get(), target, *resources_, slot_);
        if (record_commands) {
            const ScopedFlag recording(recording_);
            record_commands(list);
        } else {
            const std::array<float, 4> black{0.0F, 0.0F, 0.0F, 1.0F};
            list.begin_rendering(black.data(), {}, 1.0F, {}, {});
            list.end_rendering();
        }
    } catch (...) {
        failure = std::current_exception();
    }
    // Also after a failure, which the next recording into this command buffer needs.
    recorder.commands->endCommandBuffer();
    if (failure) {
        std::rethrow_exception(failure);
    }
}

bool MetalDevice::run_compute_job(const std::function<void(CommandList&)>& /*record*/) {
    not_implemented("run_compute_job", "T008");
}

BufferHandle MetalDevice::create_buffer(const BufferDesc& desc) {
    const AutoreleasePool pool;
    return resources_->create_buffer(desc);
}

// Every use of a resource, recorded or an upload, is part of the next submission at the latest.
void MetalDevice::destroy_buffer(BufferHandle buffer) {
    resources_->destroy(buffer, queue_->submitted() + 1);
}

void MetalDevice::upload_buffer_data(BufferHandle buffer, std::size_t offset, const void* data,
                                     std::size_t size) {
    const AutoreleasePool pool;
    resources_->upload(buffer, offset, data, size);
}

ImageHandle MetalDevice::create_image(const ImageDesc& desc) {
    const AutoreleasePool pool;
    return resources_->create_image(desc);
}

void MetalDevice::destroy_image(ImageHandle image) {
    resources_->destroy(image, queue_->submitted() + 1);
}

std::optional<std::vector<std::uint8_t>>
MetalDevice::read_image_rgba8_sync(ImageHandle image, std::uint32_t x, std::uint32_t y,
                                   std::uint32_t width, std::uint32_t height) {
    const MetalImage* const source = resources_->find(image);
    if (recording_ || source == nullptr) {
        return std::nullopt;
    }
    const std::size_t size = rgba8_bytes(source->desc, x, y, width, height);
    if (size == 0) {
        return std::nullopt;
    }
    const AutoreleasePool pool;
    queue_->require_alive();
    const Ref<MTL::Buffer> staging = resources_->create_staging(size);
    submit_and_wait([&](MTL4::CommandBuffer& commands) {
        MTL4::ComputeCommandEncoder& copy = *commands.computeCommandEncoder();
        copy.barrierAfterQueueStages(MTL::StageAll, MTL::StageBlit, MTL4::VisibilityOptionDevice);
        copy.copyFromTexture(source->texture.get(), 0, 0, MTL::Origin(x, y, 0),
                             MTL::Size(width, height, 1), staging.get(), 0, std::size_t{width} * 4,
                             size);
        copy.endEncoding();
    });
    std::vector<std::uint8_t> pixels(size);
    std::memcpy(pixels.data(), staging->contents(), size);
    resources_->retire(NS::RetainPtr<MTL::Allocation>(staging.get()), immediate_.value);
    return pixels;
}

PipelineHandle MetalDevice::create_graphics_pipeline(const GraphicsPipelineDesc& desc) {
    require_push_constant_size(desc.push_constant_size);
    not_implemented("create_graphics_pipeline", "T007");
}

PipelineHandle MetalDevice::create_compute_pipeline(const ComputePipelineDesc& desc) {
    require_push_constant_size(desc.push_constant_size);
    not_implemented("create_compute_pipeline", "T008");
}

void MetalDevice::destroy_pipeline(PipelineHandle /*pipeline*/) {
    not_implemented("destroy_pipeline", "T007");
}

MemoryRequirements MetalDevice::memory_requirements(const ImageDesc& /*desc*/) const {
    not_implemented("memory_requirements", "T006");
}

MemoryRequirements MetalDevice::memory_requirements(const BufferDesc& /*desc*/) const {
    not_implemented("memory_requirements", "T006");
}

MemoryHandle MetalDevice::create_memory(const MemoryRequirements& /*requirements*/) {
    not_implemented("create_memory", "T006");
}

void MetalDevice::destroy_memory(MemoryHandle /*memory*/) {
    not_implemented("destroy_memory", "T006");
}

ImageHandle MetalDevice::create_placed_image(const ImageDesc& /*desc*/, MemoryHandle /*memory*/,
                                             std::uint64_t /*offset*/) {
    not_implemented("create_placed_image", "T006");
}

BufferHandle MetalDevice::create_placed_buffer(const BufferDesc& /*desc*/, MemoryHandle /*memory*/,
                                               std::uint64_t /*offset*/) {
    not_implemented("create_placed_buffer", "T006");
}

std::optional<std::array<std::uint32_t, 2>>
MetalDevice::read_image_pixel_uint2_sync(ImageHandle /*image*/, std::uint32_t /*x*/,
                                         std::uint32_t /*y*/) {
    not_implemented("read_image_pixel_uint2_sync", "T006");
}

Texture MetalDevice::create_texture_from_file(const std::filesystem::path& /*path*/) {
    not_implemented("create_texture_from_file", "T006");
}

Texture MetalDevice::create_texture(const TextureDesc& /*desc*/,
                                    std::span<const std::byte> /*pixels*/) {
    not_implemented("create_texture", "T006");
}

Texture MetalDevice::begin_texture(const TextureDesc& /*desc*/) {
    not_implemented("begin_texture", "T006");
}

void MetalDevice::upload_texture_rows(Texture /*texture*/, std::uint32_t /*first_row*/,
                                      std::span<const std::byte> /*pixels*/) {
    not_implemented("upload_texture_rows", "T006");
}

void MetalDevice::destroy_texture(Texture /*texture*/) {
    not_implemented("destroy_texture", "T006");
}

std::uint32_t MetalDevice::free_texture_slots() const noexcept {
    return 0; // no table yet (0048:T006)
}

ImageHandle MetalDevice::create_sampled_image(const SampledImageDesc& /*desc*/,
                                              std::span<const std::byte> /*data*/) {
    not_implemented("create_sampled_image", "T006");
}

} // namespace aurore::rhi
