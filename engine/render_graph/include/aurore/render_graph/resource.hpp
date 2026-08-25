#pragma once

#include <cstdint>

#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>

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
};

[[nodiscard]] constexpr aurore::rhi::ResourceState usage_to_resource_state(Usage usage) noexcept {
    switch (usage) {
    case Usage::ColorAttachment:
        return aurore::rhi::ResourceState::ColorAttachmentWrite;
    case Usage::DepthAttachment:
        return aurore::rhi::ResourceState::DepthAttachmentWrite;
    case Usage::Sampled:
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
