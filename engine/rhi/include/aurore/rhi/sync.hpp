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
};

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
