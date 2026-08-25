#pragma once

#include <functional>
#include <string>
#include <vector>

#include <aurore/render_graph/resource.hpp>
#include <aurore/rhi/command_list.hpp>

namespace aurore::render_graph {

// A single (resource, usage) declaration within a pass's read or write
// list.
struct ResourceAccess {
    GraphImageHandle resource;
    Usage usage = Usage::Sampled;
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
