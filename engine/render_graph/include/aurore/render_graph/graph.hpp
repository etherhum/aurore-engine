#pragma once

#include <aurore/render_graph/pass.hpp>
#include <aurore/render_graph/resource.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace aurore::render_graph {

// One derived barrier the compiled graph places before executing a pass
// (T006). `resource` identifies which tracked resource transitions;
// `before`/`after` are RHI ResourceStates (Vulkan-free) that Execute()
// hands to the RHI's existing Synchronization2 primitives.
struct CompiledBarrier {
    GraphImageHandle resource;
    aurore::rhi::ResourceState before = aurore::rhi::ResourceState::Undefined;
    aurore::rhi::ResourceState after = aurore::rhi::ResourceState::Undefined;
};

// One entry in the compiled execution schedule: which originally-declared
// pass runs, and the barriers to place immediately before it.
struct CompiledPassInfo {
    std::size_t pass_index = 0;
    std::string name;
    std::vector<CompiledBarrier> barriers;
};

// A DAG compiler on top of the RHI (spec 0003 R1/R2, ADR-0006 Option A):
// passes declare resource reads/writes, Compile() topologically sorts
// them and derives a full barrier schedule, Execute() plays that schedule
// back. No Vulkan types in the public interface (mirrors ADR-0003's rule
// for the RHI itself) — only aurore::rhi's own Vulkan-free types are
// used.
//
// Not thread-safe. Intended usage: construct, ImportResource for each
// externally-owned resource used this frame, AddPass for each pass,
// Compile, Execute, then discard (rebuilt every frame — no caching at
// this scale, per plan.md).
class RenderGraph {
public:
    // Registers an externally-owned image resource (e.g. a swapchain
    // image or the graph-owner's transient depth image) the graph does
    // not allocate/free — only tracks state transitions for across this
    // frame's passes. `initial_state` is the resource's state before any
    // pass in this graph runs.
    [[nodiscard]] GraphImageHandle import_resource(aurore::rhi::ImageHandle image,
                                                   aurore::rhi::ResourceState initial_state);

    // Registers the current frame's swapchain image as a graph resource.
    // The swapchain image has no generic aurore::rhi::ImageHandle (the
    // backend owns it internally, see CommandList::transition_swapchain_image) —
    // Execute() uses the swapchain-specific transition primitive for this
    // resource instead of the generic one.
    [[nodiscard]] GraphImageHandle import_swapchain_image(aurore::rhi::ResourceState initial_state);

    // Declares a pass. Passes are compiled (T006) into a dependency-
    // respecting execution order — callers do not need to add passes in
    // final execution order, though for M3's simple 1-2 pass frames,
    // declaration order and execution order coincide.
    void add_pass(PassDesc desc);

    // Topologically sorts passes by resource dependency (a pass reading
    // resource R executes after the last pass that wrote R; a pass
    // writing R executes after any prior reads/writes of R) and derives
    // one barrier per required resource-state transition, reusing the
    // RHI's existing ResourceState model (not reimplementing
    // stage/access/layout translation — that stays in vulkan_barriers.cpp,
    // T006). Safe to call once per frame after all passes are added.
    void compile();

    // Plays back the compiled schedule in order: places each pass's
    // precomputed barriers via the RHI's existing sync API, then invokes
    // the pass's recorded callback (T007). Requires compile() to have
    // been called first.
    void execute(aurore::rhi::CommandList& cmd) const;

    // Exposed for GPU-independent unit testing (T013): the compiled
    // execution order and per-pass barrier schedule, valid after
    // compile().
    [[nodiscard]] const std::vector<CompiledPassInfo>& compiled_passes() const noexcept {
        return compiled_;
    }

private:
    struct ResourceRecord {
        aurore::rhi::ImageHandle image; // invalid for the swapchain pseudo-resource
        bool is_swapchain = false;
        aurore::rhi::ResourceState current_state = aurore::rhi::ResourceState::Undefined;
    };

    std::vector<PassDesc> passes_;
    std::vector<ResourceRecord> resources_;
    std::vector<CompiledPassInfo> compiled_;
};

} // namespace aurore::render_graph
