#include "metal_resources.hpp"

#include <aurore/rhi/device.hpp>

#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>

#include "metal_format.hpp"

namespace aurore::rhi {

namespace {

// The largest 2D texture of the GPUs that run Metal 4.
constexpr std::uint32_t kMaxExtent = 16384;
constexpr std::uint32_t kMaxLayers = 2048;

// Every placed resource is private, so all of them fit the same heaps.
constexpr std::uint32_t kPrivateMemory = 1;

// Nothing in the backend relies on Metal's own hazard tracking (ADR-0051 Decision 2).
constexpr MTL::ResourceOptions kShared =
    MTL::ResourceStorageModeShared | MTL::ResourceHazardTrackingModeUntracked;
constexpr MTL::ResourceOptions kPrivate =
    MTL::ResourceStorageModePrivate | MTL::ResourceHazardTrackingModeUntracked;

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

Ref<MTL::TextureDescriptor> texture_descriptor(const ImageDesc& desc) {
    if (desc.width == 0 || desc.height == 0 || desc.width > kMaxExtent ||
        desc.height > kMaxExtent || desc.array_layers == 0 || desc.array_layers > kMaxLayers) {
        throw std::invalid_argument(
            "create_image: an extent or the layer count is 0 or above the device's limit");
    }
    auto info = make_descriptor<MTL::TextureDescriptor>();
    info->setTextureType(desc.array_layers > 1 ? MTL::TextureType2DArray : MTL::TextureType2D);
    info->setPixelFormat(pixel_format(desc.format));
    info->setWidth(desc.width);
    info->setHeight(desc.height);
    info->setArrayLength(desc.array_layers);
    info->setUsage(texture_usage(desc.usage));
    info->setResourceOptions(kPrivate);
    return info;
}

MTL::TextureType texture_type(TextureShape shape) {
    switch (shape) {
    case TextureShape::Texture2D:
        return MTL::TextureType2D;
    case TextureShape::Texture2DArray:
        return MTL::TextureType2DArray;
    case TextureShape::TextureCube:
        return MTL::TextureTypeCube;
    case TextureShape::Texture3D:
        return MTL::TextureType3D;
    }
    throw std::invalid_argument("Unknown TextureShape");
}

// Whole alignment steps, so that any two resources may be neighbours.
MemoryRequirements requirements_of(const MTL::SizeAndAlign& needs) {
    return {.size = (needs.size + needs.align - 1) / needs.align * needs.align,
            .alignment = needs.align,
            .memory_types = kPrivateMemory};
}

} // namespace

MetalResources::MetalResources(MTL::Device& device, const MetalQueue& queue,
                               MetalResidency& residency, MetalUploads& uploads)
    : device_(device), queue_(queue), residency_(residency), uploads_(uploads),
      textures_(device, residency) {}

BufferHandle MetalResources::create_buffer(const BufferDesc& desc) {
    if (desc.size == 0 || desc.size > device_.maxBufferLength()) {
        throw std::invalid_argument("create_buffer: the size is 0 or above the device's limit");
    }
    // Every GPU with Metal 4 shares its memory with the CPU, so a buffer that takes uploads is
    // visible to both and its first ones are plain writes.
    const bool visible =
        desc.memory != MemoryUsage::GpuOnly || has_flag(desc.usage, BufferUsage::TransferDst);
    auto buffer = own(device_.newBuffer(desc.size, visible ? kShared : kPrivate), "buffer");
    residency_.add(buffer.get());
    const std::uint64_t id = next_id_++;
    buffers_.emplace(
        id,
        MetalBuffer{.buffer = std::move(buffer), .desc = desc, .created_at = queue_.submitted()});
    return {.id = id};
}

ImageHandle MetalResources::add_image(MetalImage image) {
    if (!image.placed) {
        residency_.add(image.texture.get());
    }
    const std::uint64_t id = next_id_++;
    images_.emplace(id, std::move(image));
    return {.id = id};
}

ImageHandle MetalResources::create_image(const ImageDesc& desc) {
    const auto info = texture_descriptor(desc);
    return add_image({.texture = own(device_.newTexture(info.get()), "texture"), .desc = desc});
}

MemoryRequirements MetalResources::memory_requirements(const BufferDesc& desc) const {
    if (desc.size == 0 || desc.size > device_.maxBufferLength()) {
        throw std::invalid_argument("create_buffer: the size is 0 or above the device's limit");
    }
    return requirements_of(device_.heapBufferSizeAndAlign(desc.size, kPrivate));
}

MemoryRequirements MetalResources::memory_requirements(const ImageDesc& desc) const {
    return requirements_of(device_.heapTextureSizeAndAlign(texture_descriptor(desc).get()));
}

MemoryHandle MetalResources::create_memory(const MemoryRequirements& requirements) {
    if (requirements.size == 0 || (requirements.memory_types & kPrivateMemory) == 0) {
        throw std::invalid_argument("create_memory: no size, or a memory type the device lacks");
    }
    const auto desc = make_descriptor<MTL::HeapDescriptor>();
    desc->setType(MTL::HeapTypePlacement);
    desc->setResourceOptions(kPrivate);
    desc->setSize(requirements.size);
    auto heap = own(device_.newHeap(desc.get()), "heap");
    residency_.add(heap.get());
    const std::uint64_t id = next_id_++;
    memories_.emplace(id, MetalMemory{.heap = std::move(heap), .size = requirements.size});
    return {.id = id};
}

MTL::Heap& MetalResources::heap_for(const MemoryRequirements& needs,
                                    const MetalPlacement& placement) const {
    const auto found = memories_.find(placement.memory.id);
    if (found == memories_.end()) {
        throw std::invalid_argument("placed resource: the memory is not live");
    }
    const std::uint64_t size = found->second.size;
    if (placement.offset % needs.alignment != 0 || placement.offset > size ||
        needs.size > size - placement.offset) {
        throw std::invalid_argument("placed resource: it does not fit the memory");
    }
    return *found->second.heap.get();
}

BufferHandle MetalResources::create_placed_buffer(const BufferDesc& desc,
                                                  const MetalPlacement& placement) {
    MTL::Heap& heap = heap_for(memory_requirements(desc), placement);
    auto buffer = own(heap.newBuffer(desc.size, kPrivate, placement.offset), "placed buffer");
    const std::uint64_t id = next_id_++;
    MetalBuffer record{.buffer = std::move(buffer), .desc = desc, .placed = true};
    record.desc.memory = MemoryUsage::GpuOnly;
    buffers_.emplace(id, std::move(record));
    return {.id = id};
}

ImageHandle MetalResources::create_placed_image(const ImageDesc& desc,
                                                const MetalPlacement& placement) {
    MTL::Heap& heap = heap_for(memory_requirements(desc), placement);
    const auto info = texture_descriptor(desc);
    return add_image({.texture = own(heap.newTexture(info.get(), placement.offset), "placed image"),
                      .desc = desc,
                      .placed = true});
}

Texture MetalResources::begin_texture(const TextureDesc& desc) {
    const std::uint32_t mip_levels = texture_mip_levels(desc);
    const ImageDesc image{.width = desc.width,
                          .height = desc.height,
                          .format = desc.format,
                          .usage = ImageUsage::Sampled | ImageUsage::TransferDst |
                                   (mip_levels > 1 ? ImageUsage::TransferSrc : ImageUsage::None)};
    const auto info = texture_descriptor(image);
    info->setMipmapLevelCount(mip_levels);
    const auto texture = own(device_.newTexture(info.get()), "texture");
    const ImageHandle handle = add_image(
        {.texture = texture, .desc = image, .mip_levels = mip_levels, .uploaded_rows = 0});
    return {.image = handle, .bindless_index = textures_.add(handle, *texture.get())};
}

void MetalResources::upload_texture_rows(ImageHandle image, std::uint32_t first_row,
                                         std::span<const std::byte> pixels) {
    const auto found = images_.find(image.id);
    if (found == images_.end() || !found->second.uploaded_rows) {
        throw std::invalid_argument("upload_texture_rows: the texture is not waiting for pixels");
    }
    MetalImage& target = found->second;
    const std::uint32_t height = target.desc.height;
    const std::size_t row_bytes = std::size_t{target.desc.width} * 4;
    if (first_row != *target.uploaded_rows || pixels.data() == nullptr || pixels.empty() ||
        pixels.size() % row_bytes != 0 || pixels.size() / row_bytes > height - first_row) {
        throw std::invalid_argument("upload_texture_rows: rows must be whole, in order and inside "
                                    "the texture");
    }
    const auto rows = static_cast<std::uint32_t>(pixels.size() / row_bytes);

    // Nothing can fail once the pixels are staged.
    const MetalUploads::Staged staged = uploads_.stage(pixels.data(), pixels.size());
    staged.copy.copyFromBuffer(&staged.buffer, staged.offset, row_bytes, 0,
                               MTL::Size(target.desc.width, rows, 1), target.texture.get(), 0, 0,
                               MTL::Origin(0, first_row, 0));
    target.uploaded_rows = first_row + rows;
    if (first_row + rows < height) {
        return;
    }
    target.uploaded_rows.reset();
    if (target.mip_levels > 1) {
        staged.copy.barrierAfterEncoderStages(MTL::StageBlit, MTL::StageBlit,
                                              MTL4::VisibilityOptionDevice);
        staged.copy.generateMipmaps(target.texture.get());
    }
}

ImageHandle MetalResources::create_sampled_image(const SampledImageDesc& desc,
                                                 std::span<const std::byte> data) {
    const ImageDesc image{.width = desc.width,
                          .height = desc.height,
                          .format = desc.format,
                          .usage = desc.usage |
                                   (data.empty() ? ImageUsage::None : ImageUsage::TransferDst),
                          .array_layers = desc.array_layers};
    const auto info = texture_descriptor(image);
    info->setMipmapLevelCount(desc.mip_levels);
    if (desc.depth > 1) {
        info->setTextureType(MTL::TextureType3D);
        info->setDepth(desc.depth);
    } else if (desc.cube) {
        info->setTextureType(MTL::TextureTypeCube);
        info->setArrayLength(1); // of whole cubes
    }
    const auto texture = own(device_.newTexture(info.get()), "texture");
    if (!data.empty()) {
        // One copy per level and layer, tightly packed. Each writes texels of its own.
        const MetalUploads::Staged staged = uploads_.stage(data.data(), data.size());
        std::size_t offset = staged.offset;
        for (std::uint32_t level = 0; level < desc.mip_levels; ++level) {
            const MTL::Size size(sampled_image_mip_extent(desc.width, level),
                                 sampled_image_mip_extent(desc.height, level),
                                 sampled_image_mip_extent(desc.depth, level));
            const std::size_t row_bytes = size.width * sampled_image_texel_bytes(desc.format);
            const std::size_t slice_bytes = row_bytes * size.height;
            for (std::uint32_t layer = 0; layer < desc.array_layers; ++layer) {
                staged.copy.copyFromBuffer(&staged.buffer, offset, row_bytes, slice_bytes, size,
                                           texture.get(), layer, level, MTL::Origin(0, 0, 0));
                offset += slice_bytes * size.depth;
            }
        }
    }
    return add_image({.texture = texture,
                      .desc = image,
                      .mip_levels = desc.mip_levels,
                      .depth = desc.depth,
                      .cube = desc.cube});
}

void MetalResources::upload_buffer(BufferHandle buffer, std::size_t offset, const void* data,
                                   std::size_t size) {
    const MetalBuffer* const target = find(buffer);
    if (target == nullptr) {
        throw std::invalid_argument("upload_buffer_data: buffer is not live");
    }
    validate_buffer_upload(target->desc.size, offset, data, size);
    if (size == 0) {
        return;
    }
    // No submission can use a buffer made since the last one. A placed buffer is private.
    const bool unused = !target->placed && target->created_at == queue_.submitted() &&
                        target->buffer->storageMode() == MTL::StorageModeShared;
    if (target->desc.memory == MemoryUsage::CpuToGpu || unused) {
        std::memcpy(static_cast<std::byte*>(target->buffer->contents()) + offset, data, size);
        return;
    }
    const MetalUploads::Staged staged = uploads_.stage(data, size);
    staged.copy.copyFromBuffer(&staged.buffer, staged.offset, target->buffer.get(), offset, size);
}

const MetalBuffer* MetalResources::find(BufferHandle handle) const {
    const auto found = buffers_.find(handle.id);
    return found == buffers_.end() ? nullptr : &found->second;
}

const MetalImage* MetalResources::find(ImageHandle handle) const {
    const auto found = images_.find(handle.id);
    return found == images_.end() ? nullptr : &found->second;
}

const MTL::Texture& MetalResources::view(ImageHandle handle, TextureShape shape,
                                         std::uint32_t base_mip, std::uint32_t mip_count) {
    MetalImage& image = images_.at(handle.id);
    const MTL::Texture& whole = *image.texture.get();
    const MTL::TextureType type = texture_type(shape);
    if (type == whole.textureType() && base_mip == 0 && mip_count == image.mip_levels) {
        return whole;
    }
    const auto found = std::ranges::find_if(image.views, [&](const MetalView& view) {
        return view.type == type && view.base_mip == base_mip && view.mip_count == mip_count;
    });
    if (found != image.views.end()) {
        return *found->texture.get();
    }
    image.views.push_back(
        {.type = type,
         .base_mip = base_mip,
         .mip_count = mip_count,
         .texture = own(image.texture->newTextureView(whole.pixelFormat(), type,
                                                      NS::Range(base_mip, mip_count),
                                                      NS::Range(0, image.desc.array_layers)),
                        "texture view")});
    return *image.views.back().texture.get();
}

void MetalResources::destroy(BufferHandle handle) {
    if (const auto node = buffers_.extract(handle.id)) {
        retire(*node.mapped().buffer.get(), node.mapped().placed);
    }
}

void MetalResources::destroy(ImageHandle handle) {
    if (auto node = images_.extract(handle.id)) {
        retire(std::move(node.mapped()), kInvalidBindlessIndex);
    }
}

void MetalResources::destroy(Texture texture) {
    if (auto node = images_.extract(texture.image.id)) {
        retire(std::move(node.mapped()), texture.bindless_index);
    }
}

void MetalResources::destroy(MemoryHandle handle) {
    if (const auto node = memories_.extract(handle.id)) {
        retire(*node.mapped().heap.get(), false);
    }
}

void MetalResources::retire(const MTL::Allocation& allocation, bool placed) {
    destroyed_.push_back(
        {.allocation = NS::RetainPtr(const_cast<MTL::Allocation*>(&allocation)), .placed = placed});
}

void MetalResources::retire(MetalImage image, std::uint32_t slot) {
    retire(*image.texture.get(), image.placed);
    destroyed_.back().slot = slot;
    destroyed_.back().views = std::move(image.views);
}

void MetalResources::retire_pipeline(const MTL::Allocation& pipeline) {
    retire(pipeline, true);
}

void MetalResources::submitted(std::uint64_t value) {
    for (Retired& destroyed : destroyed_) {
        destroyed.value = value;
        retired_.push_back(std::move(destroyed));
    }
    destroyed_.clear();
}

void MetalResources::collect(std::uint64_t completed) {
    const auto end = std::ranges::find_if(
        retired_, [completed](const Retired& retired) { return retired.value > completed; });
    for (auto it = retired_.begin(); it != end; ++it) {
        if (!it->placed) {
            residency_.remove(it->allocation.get());
        }
        textures_.remove(it->slot); // not a slot for anything but a texture
    }
    // The set must have let go of an object before it dies.
    residency_.commit();
    retired_.erase(retired_.begin(), end);
}

void MetalResources::collect_all() {
    submitted(queue_.submitted());
    collect(std::numeric_limits<std::uint64_t>::max());
}

} // namespace aurore::rhi
