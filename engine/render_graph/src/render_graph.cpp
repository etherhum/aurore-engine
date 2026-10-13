#include <aurore/render_graph/graph.hpp>

#include <algorithm>
#include <cstdint>
#include <unordered_set>

namespace aurore::render_graph {

GraphImageHandle RenderGraph::import_resource(aurore::rhi::ImageHandle image,
                                              aurore::rhi::ResourceState initial_state) {
    const std::uint64_t id = resources_.size() + 1;
    resources_.push_back(ResourceRecord{
        .image = image,
        .is_swapchain = false,
        .current_state = initial_state,
    });
    return GraphImageHandle{.id = id};
}

GraphImageHandle RenderGraph::import_swapchain_image(aurore::rhi::ResourceState initial_state) {
    const std::uint64_t id = resources_.size() + 1;
    resources_.push_back(ResourceRecord{
        .image = aurore::rhi::ImageHandle{},
        .is_swapchain = true,
        .current_state = initial_state,
    });
    return GraphImageHandle{.id = id};
}

void RenderGraph::add_pass(PassDesc desc) {
    passes_.push_back(std::move(desc));
}

void RenderGraph::compile() {
    const std::size_t pass_count = passes_.size();

    // 1. Build per-resource access lists (declaration order) and, from
    // them, the pass dependency edges: a pass depends on (must execute
    // after) the last write to a resource it also accesses, and a write
    // depends on any reads of that resource since the last write
    // (write-after-read). This is the DAG edge set Compile() derives
    // (T006) — deliberately resource-driven, not just declaration order,
    // so a reordered/hand-built pass list still compiles correctly.
    std::vector<std::vector<std::size_t>> adjacency(
        pass_count); // pass -> passes that must run after it
    std::vector<std::size_t> in_degree(pass_count, 0);
    std::vector<std::unordered_set<std::size_t>> edge_seen(pass_count);

    auto add_edge = [&](std::size_t before, std::size_t after) {
        if (before == after) {
            return;
        }
        if (edge_seen[before].insert(after).second) {
            adjacency[before].push_back(after);
            in_degree[after]++;
        }
    };

    // resource_index (0-based, GraphImageHandle::id - 1) -> writers/readers
    // in declaration order. v0 assumption (sufficient for M3's simple
    // frames, see plan.md): each resource is written by zero or more
    // passes and then read by zero or more passes within a single graph
    // — not a full multi-generation ping-pong dependency tracker. The
    // *last declared* writer is treated as the producer every reader (and
    // any later writer) depends on; writers among themselves are ordered
    // by declaration (WAW).
    std::vector<std::vector<std::size_t>> writers_per_resource(resources_.size());
    std::vector<std::vector<std::size_t>> readers_per_resource(resources_.size());

    for (std::size_t pass_index = 0; pass_index < pass_count; ++pass_index) {
        const PassDesc& pass = passes_[pass_index];
        for (const auto& access : pass.reads) {
            if (access.resource.valid() && access.resource.id - 1 < resources_.size()) {
                readers_per_resource[access.resource.id - 1].push_back(pass_index);
            }
        }
        for (const auto& access : pass.writes) {
            if (access.resource.valid() && access.resource.id - 1 < resources_.size()) {
                writers_per_resource[access.resource.id - 1].push_back(pass_index);
            }
        }
    }

    for (std::size_t resource_index = 0; resource_index < resources_.size(); ++resource_index) {
        const auto& writers = writers_per_resource[resource_index];
        const auto& readers = readers_per_resource[resource_index];

        for (std::size_t i = 1; i < writers.size(); ++i) {
            add_edge(writers[i - 1], writers[i]); // WAW, declaration order.
        }

        if (!writers.empty()) {
            const std::size_t producer = writers.back();
            for (const std::size_t reader : readers) {
                add_edge(producer, reader); // RAW.
            }
        }
    }

    // 2. Kahn's algorithm, tie-broken by original declaration index for
    // deterministic, intuitive ordering when passes are independent.
    std::vector<std::size_t> ready;
    for (std::size_t i = 0; i < pass_count; ++i) {
        if (in_degree[i] == 0) {
            ready.push_back(i);
        }
    }
    std::ranges::sort(ready);

    std::vector<std::size_t> order;
    order.reserve(pass_count);
    while (!ready.empty()) {
        const std::size_t next = ready.front();
        ready.erase(ready.begin());
        order.push_back(next);

        std::vector<std::size_t> newly_ready;
        for (const std::size_t dependent : adjacency[next]) {
            if (--in_degree[dependent] == 0) {
                newly_ready.push_back(dependent);
            }
        }
        std::ranges::sort(newly_ready);
        for (const std::size_t r : newly_ready) {
            const auto insert_pos = std::ranges::lower_bound(ready, r);
            ready.insert(insert_pos, r);
        }
    }
    // If a cycle exists (shouldn't with well-formed passes), fall back to
    // declaration order for any remaining passes rather than dropping them.
    if (order.size() < pass_count) {
        std::vector<bool> placed(pass_count, false);
        for (const std::size_t p : order) {
            placed[p] = true;
        }
        for (std::size_t i = 0; i < pass_count; ++i) {
            if (!placed[i]) {
                order.push_back(i);
            }
        }
    }

    // 3. Walk the sorted order and derive one barrier per resource-state
    // transition required by each pass's accesses (reads considered
    // before writes, matching typical "sample while writing elsewhere"
    // usage). Resource current_state is updated as we go so distinct
    // passes needing the same target state don't get redundant barriers.
    compiled_.clear();
    compiled_.reserve(pass_count);

    for (const std::size_t pass_index : order) {
        const PassDesc& pass = passes_[pass_index];
        CompiledPassInfo info{.pass_index = pass_index, .name = pass.name, .barriers = {}};

        auto process = [&](const ResourceAccess& access) {
            if (!access.resource.valid() || access.resource.id - 1 >= resources_.size()) {
                return;
            }
            ResourceRecord& record = resources_[access.resource.id - 1];
            const aurore::rhi::ResourceState target_state = usage_to_resource_state(access.usage);
            if (record.current_state != target_state) {
                info.barriers.push_back(CompiledBarrier{
                    .resource = access.resource,
                    .before = record.current_state,
                    .after = target_state,
                });
                record.current_state = target_state;
            }
        };

        for (const auto& access : pass.reads) {
            process(access);
        }
        for (const auto& access : pass.writes) {
            process(access);
        }

        compiled_.push_back(std::move(info));
    }
}

void RenderGraph::execute(aurore::rhi::CommandList& cmd) const {
    for (const CompiledPassInfo& info : compiled_) {
        for (const CompiledBarrier& barrier : info.barriers) {
            if (!barrier.resource.valid() || barrier.resource.id - 1 >= resources_.size()) {
                continue;
            }
            const ResourceRecord& record = resources_[barrier.resource.id - 1];
            if (record.is_swapchain) {
                cmd.transition_swapchain_image({.before = barrier.before, .after = barrier.after});
            } else {
                cmd.transition_image(record.image, barrier.before, barrier.after);
            }
        }

        const PassDesc& pass = passes_[info.pass_index];
        if (pass.execute) {
            pass.execute(cmd);
        }
    }
}

} // namespace aurore::render_graph
