#pragma once

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>

#include <cstdint>

namespace aurore::render_graph {

// How a pass uses a resource. Maps 1:1 onto the RHI's existing
// aurore::rhi::ResourceState (see usage_to_resource_state below) —
// deliberately not a parallel taxonomy (spec 0003 plan.md).
enum class Usage {
    ColorAttachment,
    DepthAttachment,
    Sampled,
    TransferSrc,
    TransferDst,
    Present,
    // Write access to one specific array layer of an image-array
    // resource (spec 0009 T008 — a shadow cascade pass writing layer
    // `i` of the shadow map depth array). Maps onto the same
    // DepthAttachmentWrite state as DepthAttachment above — no new
    // ResourceState needed (plan.md): compile()'s existing whole-
    // resource state tracking already derives the correct barrier
    // schedule for N sequential layer writes (see ResourceAccess::layer
    // below and test_render_graph.cpp for why per-layer state tracking
    // isn't needed here).
    DepthAttachmentLayer,
    // Read access to the whole array of an image-array resource (spec
    // 0009 T008 — the color pass sampling all shadow cascades via a
    // texture2DArray). Maps onto the same ShaderReadOnly state as
    // Sampled above.
    SampledArray,
};

[[nodiscard]] constexpr aurore::rhi::ResourceState usage_to_resource_state(Usage usage) noexcept {
    switch (usage) {
    case Usage::ColorAttachment:
        return aurore::rhi::ResourceState::ColorAttachmentWrite;
    case Usage::DepthAttachment:
    case Usage::DepthAttachmentLayer:
        return aurore::rhi::ResourceState::DepthAttachmentWrite;
    case Usage::Sampled:
    case Usage::SampledArray:
        return aurore::rhi::ResourceState::ShaderReadOnly;
    case Usage::TransferSrc:
        return aurore::rhi::ResourceState::TransferSrc;
    case Usage::TransferDst:
        return aurore::rhi::ResourceState::TransferDst;
    case Usage::Present:
        return aurore::rhi::ResourceState::PresentSrc;
    }
    return aurore::rhi::ResourceState::Undefined;
}

struct GraphImageTag {};
// Opaque handle identifying a resource (imported or transient) tracked by
// a RenderGraph instance. RHI-free (ADR-0003): does not carry a Vulkan
// type, only the RHI's own handle types are used underneath.
using GraphImageHandle = aurore::rhi::Handle<GraphImageTag>;

} // namespace aurore::render_graph
