#pragma once

#include <aurore/rhi/bind_group.hpp>
#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/types.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include "metal_bindless_table.hpp"
#include "metal_common.hpp"
#include "metal_queue.hpp"
#include "metal_residency.hpp"
#include "metal_uploads.hpp"

namespace aurore::rhi {

struct MetalBuffer {
    Ref<MTL::Buffer> buffer;
    BufferDesc desc;
    std::uint64_t created_at = 0; // the last submission before it
    bool placed = false;
};

// A part of an image, seen through the shape a shader declares.
struct MetalView {
    MTL::TextureType type = MTL::TextureType2D;
    std::uint32_t base_mip = 0;
    std::uint32_t mip_count = 1;
    Ref<MTL::Texture> texture;
};

struct MetalImage {
    Ref<MTL::Texture> texture;
    ImageDesc desc;
    std::uint32_t mip_levels = 1;
    std::uint32_t depth = 1;
    bool cube = false;
    // Made when a parameter block first names them, and kept as long as the image.
    std::vector<MetalView> views{};
    // Set while a texture waits for pixels.
    std::optional<std::uint32_t> uploaded_rows = std::nullopt;
    bool placed = false;
};

// A block of memory for placed resources. Metal may round its heap up.
struct MetalMemory {
    Ref<MTL::Heap> heap;
    std::uint64_t size = 0;
};

// Where a placed resource lies.
struct MetalPlacement {
    MemoryHandle memory;
    std::uint64_t offset = 0;
};

// The buffers, images, textures and memory blocks of a device. A destroyed one loses its handle at
// once, and its memory and its texture slot when the GPU has finished with it.
class MetalResources {
public:
    MetalResources(MTL::Device& device, const MetalQueue& queue, MetalResidency& residency,
                   MetalUploads& uploads);

    [[nodiscard]] BufferHandle create_buffer(const BufferDesc& desc);
    [[nodiscard]] ImageHandle create_image(const ImageDesc& desc);

    [[nodiscard]] MemoryRequirements memory_requirements(const BufferDesc& desc) const;
    [[nodiscard]] MemoryRequirements memory_requirements(const ImageDesc& desc) const;
    [[nodiscard]] MemoryHandle create_memory(const MemoryRequirements& requirements);
    [[nodiscard]] BufferHandle create_placed_buffer(const BufferDesc& desc,
                                                    const MetalPlacement& placement);
    [[nodiscard]] ImageHandle create_placed_image(const ImageDesc& desc,
                                                  const MetalPlacement& placement);

    // A texture without pixels, in the next free slot. `desc` is valid and a slot is free.
    [[nodiscard]] Texture begin_texture(const TextureDesc& desc);
    void upload_texture_rows(ImageHandle image, std::uint32_t first_row,
                             std::span<const std::byte> pixels);
    [[nodiscard]] const MetalBindlessTable& textures() const noexcept {
        return textures_;
    }
    // `desc` and the size of `data` are valid.
    [[nodiscard]] ImageHandle create_sampled_image(const SampledImageDesc& desc,
                                                   std::span<const std::byte> data);
    void upload_buffer(BufferHandle buffer, std::size_t offset, const void* data, std::size_t size);

    // Null for a handle that is not live.
    [[nodiscard]] const MetalBuffer* find(BufferHandle handle) const;
    [[nodiscard]] const MetalImage* find(ImageHandle handle) const;
    // `mip_count` levels from `base_mip`, and every layer, of a live image that has them and can be
    // seen as `shape` (bind_group_error).
    [[nodiscard]] const MTL::Texture& view(ImageHandle handle, TextureShape shape,
                                           std::uint32_t base_mip, std::uint32_t mip_count);

    void destroy(BufferHandle handle);
    void destroy(ImageHandle handle);
    void destroy(Texture texture);
    void destroy(MemoryHandle handle);
    // Keeps a destroyed pipeline until the GPU has finished with it.
    void retire_pipeline(const MTL::Allocation& pipeline);

    // The frame or job that `value` ends is submitted: it is the last that may use what was
    // destroyed since the one before. An upload batch does not count, since a frame still being
    // recorded comes after it.
    void submitted(std::uint64_t value);
    // Frees what no submission after `completed` uses.
    void collect(std::uint64_t completed);
    // Frees everything destroyed: the GPU is idle and nothing is being recorded.
    void collect_all();

private:
    struct Retired {
        Ref<MTL::Allocation> allocation;
        bool placed = false; // not in the residency set: its heap is, and a pipeline needs none
        std::uint32_t slot = kInvalidBindlessIndex;
        std::vector<MetalView> views{}; // of the image
        std::uint64_t value = 0;
    };

    [[nodiscard]] ImageHandle add_image(MetalImage image);
    // The heap of `placement`, which has room for `needs`.
    [[nodiscard]] MTL::Heap& heap_for(const MemoryRequirements& needs,
                                      const MetalPlacement& placement) const;
    void retire(const MTL::Allocation& allocation, bool placed);
    void retire(MetalImage image, std::uint32_t slot);

    MTL::Device& device_;
    const MetalQueue& queue_;
    MetalResidency& residency_;
    MetalUploads& uploads_;
    std::unordered_map<std::uint64_t, MetalBuffer> buffers_;
    std::unordered_map<std::uint64_t, MetalImage> images_;
    std::unordered_map<std::uint64_t, MetalMemory> memories_;
    MetalBindlessTable textures_;
    std::vector<Retired> destroyed_; // since the last submitted()
    std::deque<Retired> retired_;    // values never decrease
    std::uint64_t next_id_ = 1;
};

} // namespace aurore::rhi
