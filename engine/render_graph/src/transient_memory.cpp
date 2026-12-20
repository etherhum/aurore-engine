// The shared memory of a graph's transient resources (ADR-0044 Decision 1).

#include <aurore/render_graph/graph.hpp>

#include <algorithm>
#include <ranges>
#include <utility>

namespace aurore::render_graph {

namespace {

struct Range {
    std::uint64_t offset = 0;
    std::uint64_t size = 0;
};

[[nodiscard]] bool overlap(const Range& a, const Range& b) noexcept {
    return a.offset < b.offset + b.size && b.offset < a.offset + a.size;
}

[[nodiscard]] std::uint64_t align_up(std::uint64_t value, std::uint64_t alignment) noexcept {
    return (value + alignment - 1) / alignment * alignment;
}

// The lowest offset at which `size` bytes meet none of `taken`.
[[nodiscard]] std::uint64_t first_fit(const std::vector<Range>& taken, std::uint64_t size,
                                      std::uint64_t alignment) {
    const auto is_free = [&](std::uint64_t offset) {
        return std::ranges::none_of(taken, [&](const Range& other) {
            return overlap({.offset = offset, .size = size}, other);
        });
    };
    if (is_free(0)) {
        return 0;
    }
    std::uint64_t best = 0;
    bool found = false;
    for (const Range& other : taken) {
        const std::uint64_t offset = align_up(other.offset + other.size, alignment);
        if ((!found || offset < best) && is_free(offset)) {
            best = offset;
            found = true;
        }
    }
    return best; // the end of the last range is always free
}

void add_state(std::vector<rhi::ResourceState>& states, rhi::ResourceState state) {
    if (!std::ranges::contains(states, state)) {
        states.push_back(state);
    }
}

} // namespace

// One block per set of memory types. The largest resource goes first, each at the lowest offset
// that no resource alive at the same time occupies.
void RenderGraph::place_transients() {
    struct Request {
        Resource* resource = nullptr;
        rhi::MemoryRequirements needs{};
    };
    std::vector<Request> requests;
    const bool clobber = pool_.mode() == TransientMode::Clobbered;
    for (Resource& resource : resources_) {
        if (!resource.placement) {
            continue;
        }
        rhi::MemoryRequirements needs = resource.kind == ResourceKind::Buffer
                                            ? pool_.request(resource.buffer_desc)
                                            : pool_.request(resource.image_desc);
        if (clobber) {
            needs.memory_types &= pool_.clobber_requirements(needs.size).memory_types;
        }
        resource.placement->size = needs.size;
        requests.push_back({.resource = &resource, .needs = needs});
    }
    std::ranges::stable_sort(requests, std::ranges::greater{},
                             [](const Request& request) { return request.needs.size; });

    std::vector<rhi::MemoryRequirements> blocks;
    for (std::size_t i = 0; i < requests.size(); ++i) {
        const rhi::MemoryRequirements& needs = requests[i].needs;
        Placement& placement = *requests[i].resource->placement;
        const auto block =
            std::ranges::find(blocks, needs.memory_types, &rhi::MemoryRequirements::memory_types);
        placement.block = static_cast<std::size_t>(block - blocks.begin());
        if (block == blocks.end()) {
            blocks.push_back({.memory_types = needs.memory_types});
        }
        std::vector<Range> taken;
        for (const Request& other : requests | std::views::take(i)) {
            const Placement& placed = *other.resource->placement;
            if (placed.block == placement.block && placed.first_pass <= placement.last_pass &&
                placement.first_pass <= placed.last_pass) {
                taken.push_back({.offset = placed.offset, .size = placed.size});
            }
        }
        placement.offset = first_fit(taken, needs.size, needs.alignment);
        rhi::MemoryRequirements& total = blocks[placement.block];
        total.size = std::max(total.size, placement.offset + needs.size);
        total.alignment = std::max(total.alignment, needs.alignment);
    }

    for (rhi::MemoryRequirements& needs : blocks) {
        if (clobber) {
            const rhi::MemoryRequirements fill = pool_.clobber_requirements(needs.size);
            needs.size = std::max(needs.size, fill.size);
            needs.alignment = std::max(needs.alignment, fill.alignment);
        }
        TransientPool::Block block = pool_.acquire_block(needs);
        std::vector<TransientPool::Resident> residents = block.residents;
        blocks_.push_back({.block = std::move(block), .residents = std::move(residents)});
    }
    for (const Request& request : requests) {
        Resource& resource = *request.resource;
        TransientPool::Block& block = blocks_[resource.placement->block].block;
        if (resource.kind == ResourceKind::Buffer) {
            resource.buffer = pool_.place(block, resource.buffer_desc, resource.placement->offset);
        } else {
            resource.image = pool_.place(block, resource.image_desc, resource.placement->offset);
        }
    }
}

// The resources whose first use this is take over the states of what used their memory last.
void RenderGraph::start_lives(std::size_t pass_index) {
    CompiledPass& pass = compiled_[pass_index];
    for (Resource& resource : resources_) {
        if (!resource.placement || resource.placement->first_use != pass_index) {
            continue;
        }
        Placement& placement = *resource.placement;
        SharedBlock& shared = blocks_[placement.block];
        for (const TransientPool::Resident& last : shared.residents) {
            if (overlap({.offset = last.offset, .size = last.size},
                        {.offset = placement.offset, .size = placement.size})) {
                for (const rhi::ResourceState state : last.states) {
                    add_state(placement.inherited, state);
                }
                placement.aliased = placement.aliased || last.image != resource.image ||
                                    last.buffer != resource.buffer;
            }
        }
        if (pool_.mode() == TransientMode::Clobbered) {
            for (const rhi::ResourceState state : placement.inherited) {
                const rhi::AliasingBarrier barrier{.before = state,
                                                   .after = rhi::ResourceState::TransferDst};
                if (!std::ranges::contains(pass.clobber_barriers, barrier)) {
                    pass.clobber_barriers.push_back(barrier);
                }
            }
            pass.clobbers.push_back(
                {.buffer =
                     pool_.place(shared.block, TransientPool::clobber_buffer(shared.block.size), 0),
                 .offset = static_cast<std::size_t>(placement.offset),
                 .size = static_cast<std::size_t>(placement.size)});
            placement.inherited = {rhi::ResourceState::TransferDst};
            placement.aliased = true;
        }
        // An image barrier names one state: a memory barrier waits for the others.
        placement.aliased = placement.aliased || (resource.kind == ResourceKind::Image &&
                                                  placement.inherited.size() > 1);
        if (resource.kind == ResourceKind::Image && !placement.inherited.empty()) {
            for (Subresource& sub : resource.subresources) {
                sub.state = placement.inherited.front();
            }
        } else if (!placement.aliased) {
            resource.buffer_states = placement.inherited;
        }
    }
}

// The resources whose last pass this is leave their own states to the next users of their memory.
void RenderGraph::end_lives(std::size_t pass_index) {
    for (const Resource& resource : resources_) {
        if (!resource.placement || resource.placement->last_pass != pass_index) {
            continue;
        }
        const Placement& placement = *resource.placement;
        TransientPool::Resident resident{.offset = placement.offset,
                                         .size = placement.size,
                                         .image = resource.image,
                                         .buffer = resource.buffer,
                                         .states = resource.buffer_states};
        if (resource.kind == ResourceKind::Image) {
            for (const Subresource& sub : resource.subresources) {
                if (sub.has_contents) {
                    add_state(resident.states, sub.state);
                }
            }
        }
        // A layer no pass touched waited for nothing, so the uses before it still count.
        std::vector<TransientPool::Resident>& residents = blocks_[placement.block].residents;
        if (std::ranges::all_of(resource.subresources, &Subresource::has_contents)) {
            std::erase_if(residents, [&](const TransientPool::Resident& last) {
                return last.offset >= placement.offset &&
                       last.offset + last.size <= placement.offset + placement.size;
            });
        }
        residents.push_back(std::move(resident));
    }
}

void RenderGraph::wait_for_aliases(const Resource& resource, rhi::ResourceState after,
                                   CompiledBarriers& barriers) const {
    if (!resource.placement || !resource.placement->aliased) {
        return;
    }
    for (const rhi::ResourceState before : resource.placement->inherited) {
        const rhi::AliasingBarrier barrier{.before = before, .after = after};
        if (!std::ranges::contains(barriers.memory, barrier)) {
            barriers.memory.push_back(barrier);
        }
    }
}

} // namespace aurore::render_graph
