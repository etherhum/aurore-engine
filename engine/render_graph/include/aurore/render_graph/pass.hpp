#pragma once

#include <aurore/render_graph/resource.hpp>
#include <aurore/rhi/command_list.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace aurore::render_graph {

// A single (resource, usage) declaration within a pass's read or write
// list.
struct ResourceAccess {
    GraphImageHandle resource;
    Usage usage = Usage::Sampled;
    // Which array layer this access targets (spec 0009 T008) — only
    // meaningful for Usage::DepthAttachmentLayer (e.g. "layer 2 of the
    // shadow map depth array"). Defaults to nullopt, meaning "whole
    // resource" (every other Usage value, including SampledArray, which
    // always reads every layer). Informational for pass authors/
    // debugging and for a future RHI-side per-layer barrier
    // optimization — compile()'s current whole-resource state tracking
    // does not need this field to derive a correct barrier schedule for
    // the shadow-cascade access pattern (N sequential layer writes, one
    // subsequent array read): see test_render_graph.cpp.
    std::optional<std::uint32_t> layer;
};

// Describes one render-graph pass: a debug name, its declared resource
// reads/writes (used by RenderGraph::compile() to derive execution order
// and barriers, T006), and a recording callback invoked with the RHI
// command list already in the right state (T007). Vulkan-free
// (ADR-0003) — only RHI-level types (CommandList) appear here.
struct PassDesc {
    std::string name;
    std::vector<ResourceAccess> reads;
    std::vector<ResourceAccess> writes;
    std::function<void(aurore::rhi::CommandList&)> execute;
};

} // namespace aurore::render_graph
