#pragma once

#include <aurore/rhi/handles.hpp>

namespace aurore::rhi {

// The abstract usage/state a resource is in, a thin mapping onto Synchronization2 stage, access
// and layout (ADR-0006). The RHI exposes the raw transition primitives only; the render graph
// decides when to use them. A state exists only when a pass needs it.
enum class ResourceState {
    Undefined,
    TransferSrc,
    TransferDst,
    VertexBufferRead,
    ColorAttachmentWrite,
    PresentSrc,
    // Sampled in a fragment shader (the bindless table or a parameter block).
    ShaderReadOnly,
    // Written by depth tests during a dynamic-rendering pass.
    DepthAttachmentWrite,
    // Written by a compute shader through a storage buffer or image binding. Paired with
    // ShaderReadOnly through CommandList::memory_barrier() for a compute-write ->
    // fragment-read hazard on a buffer.
    ComputeWrite,
    // Sampled by a compute shader (ADR-0023 section 4): the compute-stage twin of ShaderReadOnly,
    // in the same shader-read-only image layout. A compute pass that reads what an earlier compute
    // dispatch wrote (the environment's mip chain) transitions ComputeWrite ->
    // ComputeShaderReadOnly between the two dispatches.
    ComputeShaderReadOnly,
    // Read as indirect draw arguments (ADR-0037 section 3): a compute pass that writes
    // CommandList::draw_indexed_indirect's arguments orders them with
    // memory_barrier(ComputeWrite, IndirectArgumentRead), and the next frame's rewrite with
    // memory_barrier(IndirectArgumentRead, ComputeWrite).
    IndirectArgumentRead,
    // Read and written by a compute shader through a storage binding (a read-modify-write buffer,
    // or a storage image a shader loads from, which needs the storage layout even to read).
    ComputeReadWrite,
    IndexBufferRead,
};

// Whether an access in `state` may write, so the next access of the resource needs a barrier even
// in the same state.
[[nodiscard]] constexpr bool is_write_state(ResourceState state) noexcept {
    switch (state) {
    case ResourceState::TransferDst:
    case ResourceState::ColorAttachmentWrite:
    case ResourceState::DepthAttachmentWrite:
    case ResourceState::ComputeWrite:
    case ResourceState::ComputeReadWrite:
        return true;
    case ResourceState::Undefined:
    case ResourceState::TransferSrc:
    case ResourceState::VertexBufferRead:
    case ResourceState::PresentSrc:
    case ResourceState::ShaderReadOnly:
    case ResourceState::ComputeShaderReadOnly:
    case ResourceState::IndirectArgumentRead:
    case ResourceState::IndexBufferRead:
        return false;
    }
    return false;
}

// A contiguous range of mip levels and array layers of one image, the addressing unit of the
// subresource transitions (CommandList::transition_image and CommandList::barriers).
struct ImageSubresourceRange {
    std::uint32_t base_mip = 0;
    std::uint32_t mip_count = 1;
    std::uint32_t base_layer = 0;
    std::uint32_t layer_count = 1;

    friend constexpr bool operator==(const ImageSubresourceRange&,
                                     const ImageSubresourceRange&) noexcept = default;
};

// Returns nullptr when `range` lies inside an image of `mip_levels` levels and `array_layers`
// layers (both counts at least 1), otherwise a static description of the first problem.
[[nodiscard]] constexpr const char*
image_subresource_range_error(const ImageSubresourceRange& range, std::uint32_t mip_levels,
                              std::uint32_t array_layers) noexcept {
    if (range.mip_count == 0 || range.layer_count == 0) {
        return "a subresource range needs at least one mip level and one layer";
    }
    // Written as a difference so a huge base cannot overflow the sum.
    if (range.base_mip >= mip_levels || range.mip_count > mip_levels - range.base_mip) {
        return "the mip range lies outside the image";
    }
    if (range.base_layer >= array_layers || range.layer_count > array_layers - range.base_layer) {
        return "the layer range lies outside the image";
    }
    return nullptr;
}

// One image transition of a CommandList::barriers batch. `before` is the state of the last use of
// `range`. `discard` drops the contents: the last use is still waited for, but nothing is kept.
struct ImageBarrier {
    ImageHandle image;
    ImageSubresourceRange range;
    ResourceState before = ResourceState::Undefined;
    ResourceState after = ResourceState::Undefined;
    bool discard = false;
};

// The same for a whole buffer. Buffers have no layout, so a read after a read needs none.
struct BufferBarrier {
    BufferHandle buffer;
    ResourceState before = ResourceState::Undefined;
    ResourceState after = ResourceState::Undefined;
};

// Orders every use of memory in `before` ahead of every use in `after`, whichever resource it goes
// through. A resource placed over another one (Device::create_memory) needs it before its first
// use: the barriers above only cover what was accessed through the resource they name.
struct AliasingBarrier {
    ResourceState before = ResourceState::Undefined;
    ResourceState after = ResourceState::Undefined;

    friend constexpr bool operator==(const AliasingBarrier&,
                                     const AliasingBarrier&) noexcept = default;
};

enum class QueueType : std::uint8_t { Graphics, AsyncCompute };

// A moment in the work of one queue, which another queue can wait for (CommandList::signal). The
// default one has always passed.
struct QueuePoint {
    QueueType queue = QueueType::Graphics;
    std::uint64_t value = 0;
};

// A transition of the current swapchain image, which the backend owns and no ImageHandle names
// (CommandList::transition_swapchain_image).
struct SwapchainImageBarrier {
    ResourceState before = ResourceState::Undefined;
    ResourceState after = ResourceState::Undefined;
};

} // namespace aurore::rhi
