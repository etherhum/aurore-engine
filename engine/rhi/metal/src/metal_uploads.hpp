#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "metal_queue.hpp"
#include "metal_residency.hpp"

namespace aurore::rhi {

// The copies from the CPU to buffers and textures (ADR-0043 Decision 6). An upload copies its bytes
// to staging memory and records its GPU copy into the open batch. The batch is submitted before the
// next submission of any kind, or earlier when the staging memory is full. It runs after all
// earlier GPU work and before all later work, and its copies apply in call order.
class MetalUploads {
public:
    // Up to four blocks, made when needed and reused once the GPU has read them.
    static constexpr std::size_t kBlockBytes = std::size_t{8} * 1024 * 1024;
    static constexpr std::size_t kBlocks = 4;

    MetalUploads(MTL::Device& device, MetalQueue& queue, MetalResidency& residency);
    // A batch that was never submitted is dropped.
    ~MetalUploads();
    MetalUploads(const MetalUploads&) = delete;
    MetalUploads& operator=(const MetalUploads&) = delete;
    MetalUploads(MetalUploads&&) = delete;
    MetalUploads& operator=(MetalUploads&&) = delete;

    struct Staged {
        MTL4::ComputeCommandEncoder& copy;
        const MTL::Buffer& buffer;
        std::size_t offset = 0;
    };
    // Copies `size` (> 0) bytes to staging memory, at a multiple of 16. The caller records its copy
    // at once: the next call may submit it. A size above kBlockBytes gets a buffer of its own, one
    // at a time. May block until the GPU has read older bytes.
    [[nodiscard]] Staged stage(const void* data, std::size_t size);

    // Submits the open batch, if any.
    void flush();
    // Frees the last buffer of a large upload once the GPU has passed its value.
    void release(std::uint64_t completed);

private:
    struct Staging {
        Ref<MTL::Buffer> buffer;
        std::size_t used = 0;
        std::uint64_t value = 0; // of the last submission that reads it
        bool pending = false;    // the open batch reads it
    };
    struct Batch {
        Ref<MTL4::CommandAllocator> allocator;
        Ref<MTL4::CommandBuffer> commands;
        std::uint64_t value = 0;
    };

    [[nodiscard]] Ref<MTL::Buffer> create_staging(std::size_t size);
    // Staging memory the open batch does not read and the GPU has finished with.
    void reclaim(Staging& staging);
    [[nodiscard]] Staging& block_for(std::size_t size);
    [[nodiscard]] Staging& large(std::size_t size);
    [[nodiscard]] MTL4::ComputeCommandEncoder& encoder();
    void close();

    MTL::Device& device_;
    MetalQueue& queue_;
    MetalResidency& residency_;
    std::array<Staging, kBlocks> blocks_;
    std::size_t block_ = 0;
    Staging large_;
    std::vector<Batch> batches_;
    std::size_t open_ = 0;                     // the batch being recorded, while encoder_ is set
    Ref<MTL4::ComputeCommandEncoder> encoder_; // null without an open batch
};

} // namespace aurore::rhi
