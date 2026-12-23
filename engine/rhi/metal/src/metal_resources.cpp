#include "metal_resources.hpp"

#include <aurore/rhi/device.hpp>

#include <cstring>
#include <utility>

namespace aurore::rhi {

namespace {

// The largest 2D texture of the GPUs that run Metal 4.
constexpr std::uint32_t kMaxExtent = 16384;
constexpr std::uint32_t kMaxLayers = 2048;

// Nothing in the backend relies on Metal's own hazard tracking (ADR-0051 Decision 2).
constexpr MTL::ResourceOptions kShared =
    MTL::ResourceStorageModeShared | MTL::ResourceHazardTrackingModeUntracked;
constexpr MTL::ResourceOptions kPrivate =
    MTL::ResourceStorageModePrivate | MTL::ResourceHazardTrackingModeUntracked;

MTL::PixelFormat pixel_format(Format format) {
    switch (format) {
    case Format::R8G8B8A8_UNORM:
        return MTL::PixelFormatRGBA8Unorm;
    case Format::R8G8B8A8_SRGB:
        return MTL::PixelFormatRGBA8Unorm_sRGB;
    case Format::B8G8R8A8_UNORM:
        return MTL::PixelFormatBGRA8Unorm;
    case Format::B8G8R8A8_SRGB:
        return MTL::PixelFormatBGRA8Unorm_sRGB;
    case Format::R32G32_SFLOAT:
        return MTL::PixelFormatRG32Float;
    case Format::R32G32B32A32_SFLOAT:
        return MTL::PixelFormatRGBA32Float;
    case Format::D32_SFLOAT:
        return MTL::PixelFormatDepth32Float;
    case Format::R32G32_UINT:
        return MTL::PixelFormatRG32Uint;
    case Format::R16G16B16A16_SFLOAT:
        return MTL::PixelFormatRGBA16Float;
    case Format::Undefined:
    case Format::R32G32B32_SFLOAT: // vertex data only
        break;
    }
    throw std::invalid_argument("create_image: Metal has no texture of this format");
}

MTL::TextureUsage texture_usage(ImageUsage usage) {
    MTL::TextureUsage result = MTL::TextureUsageUnknown;
    if (has_flag(usage, ImageUsage::ColorAttachment) ||
        has_flag(usage, ImageUsage::DepthStencilAttachment)) {
        result |= MTL::TextureUsageRenderTarget;
    }
    if (has_flag(usage, ImageUsage::Sampled)) {
        result |= MTL::TextureUsageShaderRead;
    }
    if (has_flag(usage, ImageUsage::Storage)) {
        result |= MTL::TextureUsageShaderRead | MTL::TextureUsageShaderWrite;
    }
    return result; // copies need no usage
}

} // namespace

MetalResources::MetalResources(MTL::Device& device) : device_(device) {
    const auto desc = make_descriptor<MTL::ResidencySetDescriptor>();
    NS::Error* error = nullptr;
    MTL::ResidencySet* const set = device_.newResidencySet(desc.get(), &error);
    residency_ = own(set, "residency set", error);
}

BufferHandle MetalResources::create_buffer(const BufferDesc& desc) {
    if (desc.size == 0 || desc.size > device_.maxBufferLength()) {
        throw std::invalid_argument("create_buffer: the size is 0 or above the device's limit");
    }
    auto buffer =
        own(device_.newBuffer(desc.size, desc.memory == MemoryUsage::GpuOnly ? kPrivate : kShared),
            "buffer");
    reside(buffer.get());
    const std::uint64_t id = next_id_++;
    buffers_.emplace(id, MetalBuffer{.buffer = std::move(buffer), .desc = desc});
    return {.id = id};
}

ImageHandle MetalResources::create_image(const ImageDesc& desc) {
    if (desc.width == 0 || desc.height == 0 || desc.width > kMaxExtent ||
        desc.height > kMaxExtent || desc.array_layers == 0 || desc.array_layers > kMaxLayers) {
        throw std::invalid_argument(
            "create_image: an extent or the layer count is 0 or above the device's limit");
    }
    const auto info = make_descriptor<MTL::TextureDescriptor>();
    info->setTextureType(desc.array_layers > 1 ? MTL::TextureType2DArray : MTL::TextureType2D);
    info->setPixelFormat(pixel_format(desc.format));
    info->setWidth(desc.width);
    info->setHeight(desc.height);
    info->setArrayLength(desc.array_layers);
    info->setUsage(texture_usage(desc.usage));
    info->setResourceOptions(kPrivate);
    auto texture = own(device_.newTexture(info.get()), "texture");
    reside(texture.get());
    const std::uint64_t id = next_id_++;
    images_.emplace(id, MetalImage{.texture = std::move(texture), .desc = desc});
    return {.id = id};
}

const MetalBuffer* MetalResources::find(BufferHandle handle) const {
    const auto found = buffers_.find(handle.id);
    return found == buffers_.end() ? nullptr : &found->second;
}

const MetalImage* MetalResources::find(ImageHandle handle) const {
    const auto found = images_.find(handle.id);
    return found == images_.end() ? nullptr : &found->second;
}

void MetalResources::destroy(BufferHandle handle, std::uint64_t value) {
    if (auto node = buffers_.extract(handle.id)) {
        retire(NS::RetainPtr<MTL::Allocation>(node.mapped().buffer.get()), value);
    }
}

void MetalResources::destroy(ImageHandle handle, std::uint64_t value) {
    if (auto node = images_.extract(handle.id)) {
        retire(NS::RetainPtr<MTL::Allocation>(node.mapped().texture.get()), value);
    }
}

void MetalResources::retire(Ref<MTL::Allocation> allocation, std::uint64_t value) {
    retired_.push_back({.allocation = std::move(allocation), .value = value});
}

void MetalResources::collect(std::uint64_t completed) {
    while (!retired_.empty() && retired_.front().value <= completed) {
        residency_->removeAllocation(retired_.front().allocation.get());
        residency_changed_ = true;
        retired_.pop_front();
    }
}

Ref<MTL::Buffer> MetalResources::create_staging(std::size_t size) {
    auto buffer = own(device_.newBuffer(size, kShared), "staging buffer");
    reside(buffer.get());
    return buffer;
}

void MetalResources::upload(BufferHandle buffer, std::size_t offset, const void* data,
                            std::size_t size) {
    const MetalBuffer* const target = find(buffer);
    if (target == nullptr) {
        throw std::invalid_argument("upload_buffer_data: buffer is not live");
    }
    validate_buffer_upload(target->desc.size, offset, data, size);
    if (size == 0) {
        return;
    }
    if (target->desc.memory == MemoryUsage::CpuToGpu) {
        std::memcpy(static_cast<std::byte*>(target->buffer->contents()) + offset, data, size);
        return;
    }
    Ref<MTL::Buffer> staging = create_staging(size);
    std::memcpy(staging->contents(), data, size);
    uploads_.push_back(
        {.staging = std::move(staging), .destination = target->buffer, .offset = offset});
}

void MetalResources::record_uploads(MTL4::CommandBuffer& commands, std::uint64_t value) {
    MTL4::ComputeCommandEncoder& copy = *commands.computeCommandEncoder();
    copy.barrierAfterQueueStages(MTL::StageAll, MTL::StageBlit, MTL4::VisibilityOptionDevice);
    for (Upload& upload : uploads_) {
        copy.copyFromBuffer(upload.staging.get(), 0, upload.destination.get(), upload.offset,
                            upload.staging->length());
        // Two uploads may write the same bytes: the later call wins.
        copy.barrierAfterEncoderStages(MTL::StageBlit, MTL::StageBlit,
                                       MTL4::VisibilityOptionDevice);
        retire(NS::RetainPtr<MTL::Allocation>(upload.staging.get()), value);
    }
    copy.barrierAfterStages(MTL::StageBlit, MTL::StageAll, MTL4::VisibilityOptionDevice);
    copy.endEncoding();
    uploads_.clear();
}

void MetalResources::reside(const MTL::Allocation* allocation) {
    residency_->addAllocation(allocation);
    residency_changed_ = true;
}

void MetalResources::commit_residency() {
    if (residency_changed_) {
        residency_->commit();
        residency_changed_ = false;
    }
}

} // namespace aurore::rhi
