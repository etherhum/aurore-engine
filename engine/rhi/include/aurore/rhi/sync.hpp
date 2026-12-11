#pragma once

#include <aurore/rhi/handles.hpp>

namespace aurore::rhi {

// The abstract usage/state a resource is in. This is a thin, faithful
// mapping onto Vulkan Synchronization2 stage/access/layout concepts (see
// ADR-0006): the RHI only exposes these raw transition primitives, it
// does not decide *when* to use them — that is the Render Graph's job
// (Phase 3). Intentionally minimal: only the states needed to render the
// M2 triangle exist here; more are added as later milestones need them.
enum class ResourceState {
    Undefined,
    TransferSrc,
    TransferDst,
    VertexBufferRead,
    ColorAttachmentWrite,
    PresentSrc,
    // Sampled in a fragment shader via the bindless descriptor set (M3,
    // R3/R4). Added alongside 2D texture upload support.
    ShaderReadOnly,
    // Written by depth/stencil tests during a dynamic-rendering pass (M3,
    // render graph transient depth resource, R2/R6). Added alongside the
    // render graph's depth+color pass.
    DepthAttachmentWrite,
    // Written by a compute shader via a storage buffer/image binding
    // (spec 0008, light-culling compute pass). Paired with
    // ShaderReadOnly (above) via CommandList::memory_barrier() to
    // express a compute-write -> fragment-read hazard for GPU-internal
    // buffers that are not represented as RHI-managed
    // BufferHandle/ImageHandle objects (see memory_barrier's comment).
    ComputeWrite,
    // Sampled (a texture / combined image sampler binding) by a compute shader (0024:T001a,
    // ADR-0023 section 4): the compute-stage twin of ShaderReadOnly, in the same shader-read-only
    // image layout. A compute pass that reads what an earlier compute dispatch wrote (the
    // environment's mip chain) transitions ComputeWrite -> ComputeShaderReadOnly between the two
    // dispatches.
    ComputeShaderReadOnly,
    // Read as indirect draw arguments (ADR-0037 section 3, 0038:T003): a compute pass that writes
    // CommandList::draw_indexed_indirect's arguments orders them with
    // memory_barrier(ComputeWrite, IndirectArgumentRead), and the next frame's rewrite with
    // memory_barrier(IndirectArgumentRead, ComputeWrite).
    IndirectArgumentRead,
};

// A contiguous range of mip levels and array layers of one image (the colour aspect), the
// addressing unit of the subresource-range CommandList::transition_image overload (0024:T001a).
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

// Image barriers in M2 only apply to the swapchain's own images, which
// the backend manages internally (there is no generic ImageHandle yet —
// texture support is a later milestone). Exposed here only so
// CommandList::transition_swapchain_image() has a typed description.
struct SwapchainImageBarrier {
    ResourceState before = ResourceState::Undefined;
    ResourceState after = ResourceState::Undefined;
};

} // namespace aurore::rhi
