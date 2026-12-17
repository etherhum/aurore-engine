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
    // Sampled in a fragment shader (the bindless table or a pass input).
    ShaderReadOnly,
    // Written by depth tests during a dynamic-rendering pass.
    DepthAttachmentWrite,
    // Written by a compute shader through a storage buffer or image binding. Paired with
    // ShaderReadOnly through CommandList::memory_barrier() for a compute-write ->
    // fragment-read hazard on memory that is not an RHI handle (see memory_barrier).
    ComputeWrite,
    // Sampled (a combined image sampler binding) by a compute shader (ADR-0023 section 4): the
    // compute-stage twin of ShaderReadOnly, in the same shader-read-only
    // image layout. A compute pass that reads what an earlier compute dispatch wrote (the
    // environment's mip chain) transitions ComputeWrite -> ComputeShaderReadOnly between the two
    // dispatches.
    ComputeShaderReadOnly,
    // Read as indirect draw arguments (ADR-0037 section 3): a compute pass that writes
    // CommandList::draw_indexed_indirect's arguments orders them with
    // memory_barrier(ComputeWrite, IndirectArgumentRead), and the next frame's rewrite with
    // memory_barrier(IndirectArgumentRead, ComputeWrite).
    IndirectArgumentRead,
};

// A contiguous range of mip levels and array layers of one image (the colour aspect), the
// addressing unit of the subresource-range CommandList::transition_image overload.
struct ImageSubresourceRange {
    std::uint32_t base_mip = 0;
    std::uint32_t mip_count = 1;
    std::uint32_t base_layer = 0;
    std::uint32_t layer_count = 1;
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

struct BufferBarrier {
    BufferHandle buffer;
    ResourceState before = ResourceState::Undefined;
    ResourceState after = ResourceState::Undefined;
};

// A transition of the current swapchain image, which the backend owns and no ImageHandle names
// (CommandList::transition_swapchain_image).
struct SwapchainImageBarrier {
    ResourceState before = ResourceState::Undefined;
    ResourceState after = ResourceState::Undefined;
};

} // namespace aurore::rhi
