#include <aurore/render_graph/graph.hpp>

#include <algorithm>
#include <array>
#include <functional>
#include <queue>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>

namespace aurore::render_graph {

namespace {

// A NaN as a 32-bit and as a 16-bit float, so a pass that uses contents nobody wrote shows it.
constexpr std::uint32_t kClobberValue = 0xFFFFFFFF;

[[noreturn]] void fail(const std::string& message) {
    throw std::logic_error("render graph: " + message);
}

[[nodiscard]] std::string in_pass(const PassDesc& pass) {
    return "pass '" + pass.name + "' ";
}

[[nodiscard]] bool overlaps(const rhi::ImageSubresourceRange& a,
                            const rhi::ImageSubresourceRange& b) noexcept {
    return a.base_mip < b.base_mip + b.mip_count && b.base_mip < a.base_mip + a.mip_count &&
           a.base_layer < b.base_layer + b.layer_count &&
           b.base_layer < a.base_layer + a.layer_count;
}

[[nodiscard]] bool usage_fits(PassKind kind, Usage usage) noexcept {
    switch (kind) {
    case PassKind::Raster: // the targets are declared apart
        return usage == Usage::FragmentRead || usage == Usage::VertexBuffer ||
               usage == Usage::IndexBuffer || usage == Usage::IndirectArgument;
    case PassKind::Compute:
    case PassKind::AsyncCompute:
        return usage == Usage::ComputeRead || usage == Usage::ComputeWrite ||
               usage == Usage::ComputeReadWrite;
    case PassKind::Copy:
        return usage == Usage::TransferSrc || usage == Usage::TransferDst;
    }
    return false;
}

[[nodiscard]] rhi::ImageUsage image_usage(Usage usage) noexcept {
    switch (usage) {
    case Usage::ColorAttachment:
        return rhi::ImageUsage::ColorAttachment;
    case Usage::DepthAttachment:
        return rhi::ImageUsage::DepthStencilAttachment;
    case Usage::FragmentRead:
    case Usage::ComputeRead:
        return rhi::ImageUsage::Sampled;
    case Usage::ComputeWrite:
    case Usage::ComputeReadWrite:
        return rhi::ImageUsage::Storage;
    case Usage::TransferSrc:
        return rhi::ImageUsage::TransferSrc;
    case Usage::TransferDst:
        return rhi::ImageUsage::TransferDst;
    case Usage::VertexBuffer:
    case Usage::IndexBuffer:
    case Usage::IndirectArgument:
        break;
    }
    return rhi::ImageUsage::None;
}

[[nodiscard]] rhi::BufferUsage buffer_usage(Usage usage) noexcept {
    switch (usage) {
    case Usage::FragmentRead:
    case Usage::ComputeRead:
    case Usage::ComputeWrite:
    case Usage::ComputeReadWrite:
        return rhi::BufferUsage::StorageBuffer;
    case Usage::VertexBuffer:
        return rhi::BufferUsage::VertexBuffer;
    case Usage::IndexBuffer:
        return rhi::BufferUsage::IndexBuffer;
    case Usage::IndirectArgument:
        return rhi::BufferUsage::IndirectBuffer;
    case Usage::TransferSrc:
        return rhi::BufferUsage::TransferSrc;
    case Usage::TransferDst:
        return rhi::BufferUsage::TransferDst;
    case Usage::ColorAttachment:
    case Usage::DepthAttachment:
        break;
    }
    return rhi::BufferUsage::None;
}

// Calls `visit` with the index of each subresource of `range` (mip-major).
template <typename Visit>
void for_each_subresource(const rhi::ImageSubresourceRange& range, std::uint32_t array_layers,
                          const Visit& visit) {
    for (std::uint32_t mip = range.base_mip; mip < range.base_mip + range.mip_count; ++mip) {
        for (std::uint32_t layer = range.base_layer; layer < range.base_layer + range.layer_count;
             ++layer) {
            visit((std::size_t{mip} * array_layers) + layer);
        }
    }
}

// Extends the last barrier over the next layer or the next whole row of layers when nothing else
// differs, so a uniform range takes one barrier.
void append_barrier(std::vector<CompiledImageBarrier>& barriers, std::size_t first,
                    const CompiledImageBarrier& next) {
    const auto joins = [&](const CompiledImageBarrier& last) {
        return last.image == next.image && last.before == next.before && last.after == next.after &&
               last.discard == next.discard;
    };
    if (barriers.size() > first && joins(barriers.back())) {
        rhi::ImageSubresourceRange& last = barriers.back().range;
        if (last.mip_count == 1 && last.base_mip == next.range.base_mip &&
            last.base_layer + last.layer_count == next.range.base_layer) {
            ++last.layer_count;
        } else {
            barriers.push_back(next);
        }
    } else {
        barriers.push_back(next);
    }
    if (barriers.size() - first < 2) {
        return;
    }
    CompiledImageBarrier& above = barriers[barriers.size() - 2];
    const CompiledImageBarrier& row = barriers.back();
    if (joins(above) && above.range.base_layer == row.range.base_layer &&
        above.range.layer_count == row.range.layer_count &&
        above.range.base_mip + above.range.mip_count == row.range.base_mip) {
        ++above.range.mip_count;
        barriers.pop_back();
    }
}

// Kahn's algorithm, the first declared pass first among those that are ready. A pass in a cycle is
// left out of the result and keeps a blocker.
[[nodiscard]] std::vector<std::size_t>
sort_topologically(const std::vector<std::vector<std::size_t>>& followers,
                   std::vector<std::size_t>& blockers) {
    std::priority_queue<std::size_t, std::vector<std::size_t>, std::greater<>> ready;
    for (std::size_t pass = 0; pass < blockers.size(); ++pass) {
        if (blockers[pass] == 0) {
            ready.push(pass);
        }
    }
    std::vector<std::size_t> order;
    order.reserve(blockers.size());
    while (!ready.empty()) {
        const std::size_t pass = ready.top();
        ready.pop();
        order.push_back(pass);
        for (const std::size_t follower : followers[pass]) {
            if (--blockers[follower] == 0) {
                ready.push(follower);
            }
        }
    }
    return order;
}

} // namespace

RenderGraph::~RenderGraph() {
    // An exported resource left the graph at execute(). Before that, the pool gets back the states
    // it gave out, so a frame that failed to record changes nothing.
    for (Resource& resource : resources_) {
        if (resource.pooled_image) {
            pool_.release(std::move(*resource.pooled_image));
        }
        if (resource.pooled_buffer) {
            pool_.release(std::move(*resource.pooled_buffer));
        }
    }
    for (SharedBlock& shared : blocks_) {
        pool_.release(std::move(shared.block));
    }
}

std::size_t RenderGraph::add_resource(Resource resource, rhi::ResourceState initial_state) {
    if (compiled_once_) {
        fail("'" + resource.name + "' was declared after compile()");
    }
    if (resource.mip_levels == 0 || resource.array_layers == 0) {
        fail("'" + resource.name + "' has no mip level or no layer");
    }
    resource.subresources.assign(std::size_t{resource.mip_levels} * resource.array_layers,
                                 {.state = initial_state,
                                  .has_contents = initial_state != rhi::ResourceState::Undefined,
                                  .needs_sync = resource.kind != ResourceKind::SwapchainImage});
    if (resource.kind == ResourceKind::Buffer && initial_state != rhi::ResourceState::Undefined) {
        resource.buffer_states = {initial_state};
    }
    resources_.push_back(std::move(resource));
    return resources_.size(); // the handle's id: the index plus one
}

GraphImageHandle RenderGraph::import_image(std::string name, const ImportedImage& image) {
    if (!image.image.valid()) {
        fail("the imported image '" + name + "' is not valid");
    }
    return {.id = add_resource({.name = std::move(name),
                                .mip_levels = image.mip_levels,
                                .array_layers = image.array_layers,
                                .any_queue = image.storage,
                                .final_state = image.final_state,
                                .image = image.image},
                               image.initial_state)};
}

GraphBufferHandle RenderGraph::import_buffer(std::string name, const ImportedBuffer& buffer) {
    if (!buffer.buffer.valid()) {
        fail("the imported buffer '" + name + "' is not valid");
    }
    return {.id = add_resource({.name = std::move(name),
                                .kind = ResourceKind::Buffer,
                                .any_queue = true,
                                .final_state = buffer.final_state,
                                .buffer = buffer.buffer},
                               buffer.initial_state)};
}

GraphImageHandle RenderGraph::import_swapchain_image() {
    return {.id = add_resource({.name = "swapchain",
                                .kind = ResourceKind::SwapchainImage,
                                .final_state = rhi::ResourceState::ColorAttachmentWrite},
                               rhi::ResourceState::ColorAttachmentWrite)};
}

GraphImageHandle RenderGraph::create_image(std::string name, const TransientImageDesc& desc) {
    if (desc.width == 0 || desc.height == 0 || desc.format == rhi::Format::Undefined) {
        fail("the transient image '" + name + "' needs a size and a format");
    }
    return {.id = add_resource({.name = std::move(name),
                                .array_layers = desc.array_layers,
                                .transient = true,
                                .image_desc = {.width = desc.width,
                                               .height = desc.height,
                                               .format = desc.format,
                                               .array_layers = desc.array_layers}},
                               rhi::ResourceState::Undefined)};
}

GraphBufferHandle RenderGraph::create_buffer(std::string name, const TransientBufferDesc& desc) {
    if (desc.size == 0) {
        fail("the transient buffer '" + name + "' needs a size");
    }
    return {.id = add_resource({.name = std::move(name),
                                .kind = ResourceKind::Buffer,
                                .transient = true,
                                .any_queue = true,
                                .buffer_desc = {.size = desc.size}},
                               rhi::ResourceState::Undefined)};
}

std::size_t RenderGraph::resource_index(std::uint64_t id, bool buffer) const {
    if (id == 0 || id > resources_.size() ||
        (resources_[id - 1].kind == ResourceKind::Buffer) != buffer) {
        fail("a handle does not belong to this graph");
    }
    return id - 1;
}

void RenderGraph::export_resource(std::size_t index, rhi::ResourceState final_state) {
    Resource& resource = resources_[index];
    if (!resource.transient || compiled_once_) {
        fail("'" + resource.name + "' can only be exported as a transient, before compile()");
    }
    resource.final_state = final_state;
}

void RenderGraph::export_image(GraphImageHandle image, rhi::ResourceState final_state) {
    export_resource(resource_index(image.id, false), final_state);
}

void RenderGraph::export_buffer(GraphBufferHandle buffer, rhi::ResourceState final_state) {
    export_resource(resource_index(buffer.id, true), final_state);
}

rhi::ImageHandle RenderGraph::image(GraphImageHandle image) const {
    const Resource& resource = resources_[resource_index(image.id, false)];
    if (!resource.image.valid()) {
        fail("'" + resource.name + "' has no image: it is the swapchain, or no kept pass uses it");
    }
    return resource.image;
}

rhi::BufferHandle RenderGraph::buffer(GraphBufferHandle buffer) const {
    const Resource& resource = resources_[resource_index(buffer.id, true)];
    if (!resource.buffer.valid()) {
        fail("'" + resource.name + "' has no buffer: no kept pass uses it");
    }
    return resource.buffer;
}

void RenderGraph::add_pass(PassDesc desc) {
    if (compiled_once_) {
        fail(in_pass(desc) + "was added after compile()");
    }
    passes_.push_back(std::move(desc));
}

// Every use of a resource by `pass`, checked against its kind and the resources.
std::vector<RenderGraph::Access> RenderGraph::collect_accesses(const PassDesc& pass) const {
    const bool raster = pass.kind == PassKind::Raster;
    if (raster != (pass.color.has_value() || pass.depth.has_value()) ||
        (pass.auxiliary && !pass.color)) {
        fail(in_pass(pass) + "declares targets that do not fit its kind");
    }

    std::vector<Access> accesses;
    const auto add_target = [&](std::size_t index, Usage usage, rhi::LoadOp load,
                                std::uint32_t layer) {
        const bool loads = load == rhi::LoadOp::Load;
        accesses.push_back({.resource = index,
                            .range = {.base_layer = layer},
                            .usage = usage,
                            .reads = loads,
                            .writes = true,
                            .overwrites = !loads});
    };
    const auto add_color = [&](GraphImageHandle image, rhi::LoadOp load) {
        const std::size_t index = resource_index(image.id, false);
        if (resources_[index].subresources.size() != 1) {
            fail(in_pass(pass) + "needs a single-layer, single-level colour target");
        }
        add_target(index, Usage::ColorAttachment, load, 0);
    };
    if (pass.color) {
        add_color(pass.color->image, pass.color->load);
    }
    if (pass.auxiliary) {
        add_color(pass.auxiliary->image, pass.auxiliary->load);
        if (resources_[accesses[0].resource].kind == ResourceKind::SwapchainImage) {
            fail(in_pass(pass) + "cannot draw an auxiliary target beside the swapchain image");
        }
    }
    if (pass.depth) {
        add_target(resource_index(pass.depth->image.id, false), Usage::DepthAttachment,
                   pass.depth->load, pass.depth->layer);
    }

    const auto add_use = [&](std::size_t index, Usage usage,
                             const rhi::ImageSubresourceRange& range) {
        const bool writes = rhi::is_write_state(usage_to_resource_state(usage));
        accesses.push_back({.resource = index,
                            .range = range,
                            .usage = usage,
                            .reads = !writes || usage == Usage::ComputeReadWrite,
                            .writes = writes});
        const bool fits_resource = resources_[index].kind == ResourceKind::Buffer
                                       ? buffer_usage(usage) != rhi::BufferUsage::None
                                       : image_usage(usage) != rhi::ImageUsage::None;
        if (!fits_resource || !usage_fits(pass.kind, usage)) {
            fail(in_pass(pass) + "uses '" + resources_[index].name +
                 "' in a way its kind does not allow");
        }
    };
    for (const ImageAccess& access : pass.images) {
        const std::size_t index = resource_index(access.image.id, false);
        const Resource& resource = resources_[index];
        add_use(index, access.usage,
                access.range.value_or(rhi::ImageSubresourceRange{
                    .mip_count = resource.mip_levels, .layer_count = resource.array_layers}));
    }
    for (const BufferAccess& access : pass.buffers) {
        add_use(resource_index(access.buffer.id, true), access.usage, {});
    }

    for (std::size_t i = 0; i < accesses.size(); ++i) {
        const Access& access = accesses[i];
        const Resource& resource = resources_[access.resource];
        if (const char* error = rhi::image_subresource_range_error(
                access.range, resource.mip_levels, resource.array_layers);
            error != nullptr) {
            fail(in_pass(pass) + "uses '" + resource.name + "': " + error);
        }
        // A write beside another use has no order, and an image has one layout at a time.
        const bool one_usage = resource.kind != ResourceKind::Buffer;
        for (std::size_t j = 0; j < i; ++j) {
            const Access& other = accesses[j];
            if (other.resource == access.resource && overlaps(other.range, access.range) &&
                (access.writes || other.writes || (one_usage && access.usage != other.usage))) {
                fail(in_pass(pass) + "uses '" + resource.name + "' in two conflicting ways");
            }
        }
    }
    return accesses;
}

std::vector<std::size_t>
RenderGraph::order_passes(const std::vector<std::vector<Access>>& accesses) const {
    std::vector<std::vector<std::size_t>> followers(passes_.size());
    std::vector<std::size_t> blockers(passes_.size(), 0);
    const auto add_edge = [&](std::size_t before, std::size_t after) {
        followers[before].push_back(after);
        ++blockers[after];
    };

    struct Use {
        std::size_t pass = 0;
        const Access* access = nullptr;
        // A read declared before any write of a resource that holds nothing: it waits for them.
        bool waits_for_writers = false;
    };
    std::vector<std::vector<Use>> uses(resources_.size());
    for (std::size_t pass = 0; pass < passes_.size(); ++pass) {
        for (const Access& access : accesses[pass]) {
            std::vector<Use>& earlier = uses[access.resource];
            Use use{.pass = pass, .access = &access};
            use.waits_for_writers =
                !access.writes && !resources_[access.resource].subresources[0].has_contents &&
                std::ranges::none_of(earlier, [&](const Use& other) {
                    return other.access->writes && overlaps(other.access->range, access.range);
                });
            for (const Use& other : earlier) {
                if (other.pass != pass && (other.access->writes || access.writes) &&
                    overlaps(other.access->range, access.range)) {
                    if (other.waits_for_writers) {
                        add_edge(pass, other.pass);
                    } else {
                        add_edge(other.pass, pass);
                    }
                }
            }
            earlier.push_back(use);
        }
    }

    const std::vector<std::size_t> order = sort_topologically(followers, blockers);
    if (order.size() != passes_.size()) {
        std::string names;
        for (std::size_t pass = 0; pass < passes_.size(); ++pass) {
            if (blockers[pass] != 0) {
                names += (names.empty() ? "'" : ", '") + passes_[pass].name + "'";
            }
        }
        fail("a dependency cycle blocks the passes " + names);
    }
    return order;
}

// Walks the order backwards knowing which contents something still needs. That decides which passes
// to keep and whether a target is stored.
void RenderGraph::schedule(const std::vector<std::size_t>& order,
                           const std::vector<std::vector<Access>>& accesses) {
    std::vector<std::vector<bool>> needed(resources_.size());
    for (std::size_t i = 0; i < resources_.size(); ++i) {
        needed[i].assign(resources_[i].subresources.size(), resources_[i].final_state.has_value());
    }
    const auto any_needed = [&](const Access& access) {
        bool any = false;
        for_each_subresource(access.range, resources_[access.resource].array_layers,
                             [&](std::size_t sub) { any = any || needed[access.resource][sub]; });
        return any;
    };

    for (const std::size_t index : std::views::reverse(order)) {
        const PassDesc& pass = passes_[index];
        const std::vector<Access>& uses = accesses[index];
        const bool kept = pass.never_cull || std::ranges::any_of(uses, [&](const Access& access) {
                              return access.writes && any_needed(access);
                          });
        if (!kept) {
            continue;
        }
        CompiledPass compiled{.pass_index = index, .name = pass.name};
        // collect_accesses() lists the targets first, in this order.
        std::size_t target = 0;
        const auto set_ops = [&](const auto& declared, rhi::AttachmentOps& ops) {
            if (declared) {
                ops = {.load = declared->load,
                       .store = any_needed(uses[target++]) ? rhi::StoreOp::Store
                                                           : rhi::StoreOp::Discard};
            }
        };
        set_ops(pass.color, compiled.color);
        set_ops(pass.auxiliary, compiled.auxiliary);
        set_ops(pass.depth, compiled.depth);
        for (const Access& access : uses) {
            if (access.overwrites || access.reads) {
                for_each_subresource(
                    access.range, resources_[access.resource].array_layers,
                    [&](std::size_t sub) { needed[access.resource][sub] = access.reads; });
            }
        }
        compiled_.push_back(std::move(compiled));
    }
    std::ranges::reverse(compiled_);
}

// A shared resource orders two passes of different queues, even between reads: the first one may
// have moved it into the state both read.
void RenderGraph::assign_queues(const std::vector<std::vector<Access>>& accesses) {
    if (!pool_.async_compute()) {
        return;
    }
    const auto uses = [&](std::size_t pass) -> const std::vector<Access>& {
        return accesses[compiled_[pass].pass_index];
    };
    const auto depends = [&](std::size_t pass, std::size_t other) {
        return std::ranges::any_of(uses(pass), [&](const Access& access) {
            return std::ranges::contains(uses(other), access.resource, &Access::resource);
        });
    };
    // For each queue, how many of the compiled passes before this one the other queue's work is
    // known to precede.
    std::array<std::size_t, 2> waited{};
    for (std::size_t pass = 0; pass < compiled_.size(); ++pass) {
        CompiledPass& compiled = compiled_[pass];
        compiled.async = passes_[compiled.pass_index].kind == PassKind::AsyncCompute &&
                         std::ranges::all_of(uses(pass), [&](const Access& access) {
                             return resources_[access.resource].any_queue;
                         });
        std::size_t& known = waited[compiled.async ? 1 : 0];
        for (std::size_t other = pass; other-- > known;) {
            if (compiled_[other].async != compiled.async && depends(pass, other)) {
                compiled.waits_for = other;
                compiled_[other].signals = true;
                known = other + 1;
                break;
            }
        }
    }
}

void RenderGraph::acquire_transients(const std::vector<std::vector<Access>>& accesses) {
    std::vector<std::optional<Placement>> lives(resources_.size());
    std::vector<bool> async(resources_.size(), false);
    for (std::size_t pass = 0; pass < compiled_.size(); ++pass) {
        for (const Access& access : accesses[compiled_[pass].pass_index]) {
            if (!lives[access.resource]) {
                lives[access.resource] = Placement{.first_pass = pass, .first_use = pass};
            }
            lives[access.resource]->last_pass = pass;
            async[access.resource] = async[access.resource] || compiled_[pass].async;
        }
    }
    for (std::size_t i = 0; i < resources_.size(); ++i) {
        Resource& resource = resources_[i];
        if (!resource.transient || !lives[i]) {
            continue;
        }
        // The order of the passes does not bound a use on the other queue, so such a resource
        // keeps its memory for the whole graph.
        if (async[i]) {
            lives[i]->first_pass = 0;
            lives[i]->last_pass = compiled_.size() - 1;
        }
        // An exported resource outlives the graph, so it has memory of its own.
        if (pool_.mode() != TransientMode::Pooled && !resource.final_state) {
            resource.placement = std::move(lives[i]);
        } else if (resource.kind == ResourceKind::Buffer) {
            resource.pooled_buffer = pool_.acquire(resource.buffer_desc);
            resource.buffer = resource.pooled_buffer->handle;
            resource.buffer_states = resource.pooled_buffer->states;
        } else {
            resource.pooled_image = pool_.acquire(resource.image_desc);
            resource.image = resource.pooled_image->handle;
            for (std::size_t layer = 0; layer < resource.subresources.size(); ++layer) {
                resource.subresources[layer].state = resource.pooled_image->states[layer];
            }
        }
    }
    place_transients();
}

// Moves `range` of an image into `after`, with a barrier where the state changes or an earlier
// write must finish first.
void RenderGraph::transition(std::size_t resource, const rhi::ImageSubresourceRange& range,
                             rhi::ResourceState after, bool discard, CompiledBarriers& barriers) {
    Resource& target = resources_[resource];
    // Those of the same image at the end of the batch may grow.
    std::size_t first = barriers.images.size();
    while (first > 0 && barriers.images[first - 1].image.id == resource + 1) {
        --first;
    }
    for_each_subresource(range, target.array_layers, [&](std::size_t index) {
        Subresource& sub = target.subresources[index];
        if (!sub.has_contents) {
            wait_for_aliases(target, after, barriers);
        }
        if (sub.state != after || (sub.needs_sync && rhi::is_write_state(sub.state))) {
            const auto mip = static_cast<std::uint32_t>(index / target.array_layers);
            const auto layer = static_cast<std::uint32_t>(index % target.array_layers);
            append_barrier(barriers.images, first,
                           {.image = {.id = resource + 1},
                            .range = {.base_mip = mip, .base_layer = layer},
                            .before = sub.state,
                            .after = after,
                            .discard = discard || !sub.has_contents});
        }
        sub.state = after;
        sub.needs_sync = true;
    });
}

// The parts of an imported image that successive passes fill, such as the cascades of a shadow map,
// move in one batch: a barrier between two passes would make the second wait for the first.
CompiledBarriers& RenderGraph::first_use_barriers(std::size_t resource,
                                                  const rhi::ImageSubresourceRange& range,
                                                  std::size_t index) {
    Resource& target = resources_[resource];
    bool first_use = true;
    for_each_subresource(range, target.array_layers, [&](std::size_t sub) {
        first_use = first_use && !std::exchange(target.subresources[sub].used, true);
    });
    const std::size_t first_pass = target.first_pass.value_or(index);
    target.first_pass = first_pass;
    const bool together =
        first_use && !target.transient && compiled_[first_pass].async == compiled_[index].async;
    return compiled_[together ? first_pass : index].barriers;
}

// Moves a buffer into one write state or a set of read states. A state that the last write is
// already visible to needs no barrier; any other waits for every use before it.
void RenderGraph::transition_buffer(std::size_t resource,
                                    const std::vector<rhi::ResourceState>& after,
                                    CompiledBarriers& barriers) {
    std::vector<rhi::ResourceState>& before = resources_[resource].buffer_states;
    const bool written = std::ranges::any_of(before, rhi::is_write_state);
    const auto visible = [&](rhi::ResourceState state) {
        return !written && std::ranges::contains(before, state);
    };
    if (!resources_[resource].subresources[0].has_contents) {
        for (const rhi::ResourceState next : after) {
            wait_for_aliases(resources_[resource], next, barriers);
        }
    }
    if (std::ranges::all_of(after, visible)) {
        return; // the next write still waits for all of `before`
    }
    for (const rhi::ResourceState next : after) {
        if (visible(next)) {
            continue;
        }
        for (const rhi::ResourceState last : before) {
            barriers.buffers.push_back(
                {.buffer = {.id = resource + 1}, .before = last, .after = next});
        }
    }
    before = after;
}

void RenderGraph::compile() {
    if (compiled_once_) {
        fail("compile() was called twice");
    }
    std::vector<std::vector<Access>> accesses;
    accesses.reserve(passes_.size());
    for (const PassDesc& pass : passes_) {
        accesses.push_back(collect_accesses(pass));
    }
    const std::vector<std::size_t> order = order_passes(accesses);
    compiled_once_ = true;
    schedule(order, accesses);
    for (const CompiledPass& pass : compiled_) {
        for (const Access& access : accesses[pass.pass_index]) {
            Resource& resource = resources_[access.resource];
            resource.image_desc.usage = resource.image_desc.usage | image_usage(access.usage);
            resource.buffer_desc.usage = resource.buffer_desc.usage | buffer_usage(access.usage);
            resource.any_queue = resource.any_queue ||
                                 rhi::has_flag(resource.image_desc.usage, rhi::ImageUsage::Storage);
        }
    }
    assign_queues(accesses);
    acquire_transients(accesses);

    for (std::size_t index = 0; index < compiled_.size(); ++index) {
        CompiledPass& pass = compiled_[index];
        const std::vector<Access>& uses = accesses[pass.pass_index];
        start_lives(index);
        for (std::size_t use = 0; use < uses.size(); ++use) {
            const Access& access = uses[use];
            Resource& resource = resources_[access.resource];
            bool readable = true;
            for_each_subresource(access.range, resource.array_layers, [&](std::size_t sub) {
                readable = readable && resource.subresources[sub].has_contents;
            });
            if (access.reads && !readable) {
                fail(in_pass(passes_[pass.pass_index]) + "reads '" + resource.name +
                     "', which nothing has written");
            }
            const auto same_buffer = [&](const Access& other) {
                return other.resource == access.resource;
            };
            if (resource.kind != ResourceKind::Buffer) {
                transition(access.resource, access.range, usage_to_resource_state(access.usage),
                           access.overwrites,
                           first_use_barriers(access.resource, access.range, index));
            } else if (std::ranges::none_of(std::span(uses).first(use), same_buffer)) {
                // All of the pass's reads of one buffer move together.
                std::vector<rhi::ResourceState> states;
                for (const Access& same : uses | std::views::filter(same_buffer)) {
                    const rhi::ResourceState state = usage_to_resource_state(same.usage);
                    if (!std::ranges::contains(states, state)) {
                        states.push_back(state);
                    }
                }
                transition_buffer(access.resource, states, pass.barriers);
            }
            if (access.writes) {
                for_each_subresource(access.range, resource.array_layers, [&](std::size_t sub) {
                    resource.subresources[sub].has_contents = true;
                });
            }
        }
        end_lives(index);
    }

    for (std::size_t i = 0; i < resources_.size(); ++i) {
        Resource& resource = resources_[i];
        if (!resource.final_state) {
            continue;
        }
        if (resource.transient &&
            !std::ranges::all_of(resource.subresources, &Subresource::has_contents)) {
            fail("'" + resource.name + "' is exported but not fully written");
        }
        // What already rests in the final state needs no barrier, even a write state: its next use
        // places it. A buffer's readers in other states move too, or that use would not wait for
        // them.
        if (resource.kind == ResourceKind::Buffer) {
            for (const rhi::ResourceState state : resource.buffer_states) {
                if (state != *resource.final_state) {
                    final_barriers_.buffers.push_back(
                        {.buffer = {.id = i + 1}, .before = state, .after = *resource.final_state});
                }
            }
            continue;
        }
        bool rests = true;
        for (Subresource& sub : resource.subresources) {
            sub.needs_sync = sub.state != *resource.final_state;
            rests = rests && !sub.needs_sync;
        }
        if (!rests) {
            transition(i, {.mip_count = resource.mip_levels, .layer_count = resource.array_layers},
                       *resource.final_state, false, final_barriers_);
        }
    }
}

void RenderGraph::record_barriers(rhi::CommandList& cmd, const CompiledBarriers& barriers) const {
    std::vector<rhi::ImageBarrier> images;
    std::vector<rhi::BufferBarrier> buffers;
    images.reserve(barriers.images.size());
    buffers.reserve(barriers.buffers.size());
    for (const CompiledImageBarrier& barrier : barriers.images) {
        const Resource& resource = resources_[barrier.image.id - 1];
        if (resource.kind == ResourceKind::SwapchainImage) {
            cmd.transition_swapchain_image({.before = barrier.before, .after = barrier.after});
        } else {
            images.push_back({.image = resource.image,
                              .range = barrier.range,
                              .before = barrier.before,
                              .after = barrier.after,
                              .discard = barrier.discard});
        }
    }
    for (const CompiledBufferBarrier& barrier : barriers.buffers) {
        buffers.push_back({.buffer = resources_[barrier.buffer.id - 1].buffer,
                           .before = barrier.before,
                           .after = barrier.after});
    }
    if (!images.empty() || !buffers.empty() || !barriers.memory.empty()) {
        cmd.barriers(images, buffers, barriers.memory);
    }
}

void RenderGraph::begin_targets(rhi::CommandList& cmd, const PassDesc& pass,
                                const CompiledPass& compiled) const {
    const rhi::ImageHandle depth = pass.depth ? image(pass.depth->image) : rhi::ImageHandle{};
    const float clear_depth = pass.depth ? pass.depth->clear : 1.0F;
    if (pass.color && resources_[pass.color->image.id - 1].kind == ResourceKind::SwapchainImage) {
        cmd.begin_rendering(pass.color->clear.data(), depth, clear_depth, compiled.color,
                            compiled.depth);
        return;
    }
    rhi::OffscreenRenderingDesc desc{.depth_image = depth,
                                     .clear_depth = clear_depth,
                                     .color_ops = compiled.color,
                                     .depth_ops = compiled.depth,
                                     .auxiliary_ops = compiled.auxiliary};
    if (pass.color) {
        desc.color_image = image(pass.color->image);
        desc.clear_color = pass.color->clear;
    }
    if (pass.auxiliary) {
        desc.auxiliary_color_image = image(pass.auxiliary->image);
        desc.auxiliary_clear_color = pass.auxiliary->clear;
    }
    if (pass.depth) {
        desc.depth_layer = pass.depth->layer;
    }
    cmd.begin_offscreen_rendering(desc);
}

void RenderGraph::record_pass(rhi::CommandList& cmd, const CompiledPass& compiled) const {
    const PassDesc& pass = passes_[compiled.pass_index];
    const rhi::ScopedLabel label(cmd, pass.name);
    if (pass.kind == PassKind::Raster) {
        begin_targets(cmd, pass, compiled);
    }
    if (pass.execute) {
        pass.execute(cmd);
    }
    if (pass.kind == PassKind::Raster) {
        cmd.end_rendering();
    }
}

void RenderGraph::execute(rhi::CommandList& graphics) {
    if (!compiled_once_ || executed_) {
        fail("execute() needs one compile() and runs once");
    }
    executed_ = true;
    // Without the second list every pass runs on this one, where the barriers are enough: they
    // were derived in this order.
    rhi::CommandList* async =
        std::ranges::any_of(compiled_, &CompiledPass::async) ? graphics.async_compute() : nullptr;
    if (async != nullptr) {
        async->wait(graphics.signal()); // the graphs before this one may share its resources
    }
    std::vector<rhi::QueuePoint> points(async != nullptr ? compiled_.size() : 0);
    for (std::size_t index = 0; index < compiled_.size(); ++index) {
        const CompiledPass& compiled = compiled_[index];
        rhi::CommandList& cmd = async != nullptr && compiled.async ? *async : graphics;
        if (async != nullptr && compiled.waits_for) {
            cmd.wait(points[*compiled.waits_for]);
        }
        if (!compiled.clobber_barriers.empty()) {
            cmd.barriers({}, {}, compiled.clobber_barriers);
        }
        for (const rhi::BufferRange& range : compiled.clobbers) {
            cmd.fill_buffer(range, kClobberValue);
        }
        // Before the label, so the pass's timing leaves out the wait for the passes before it.
        record_barriers(cmd, compiled.barriers);
        record_pass(cmd, compiled);
        if (async != nullptr && compiled.signals) {
            points[index] = cmd.signal();
        }
    }
    if (async != nullptr) {
        graphics.wait(async->signal());
    }
    record_barriers(graphics, final_barriers_);

    for (Resource& resource : resources_) {
        if (resource.transient && resource.final_state) {
            if (resource.pooled_image) {
                pool_.forget(*resource.pooled_image);
                resource.pooled_image.reset();
            }
            if (resource.pooled_buffer) {
                pool_.forget(*resource.pooled_buffer);
                resource.pooled_buffer.reset();
            }
        } else if (resource.pooled_buffer) {
            resource.pooled_buffer->states = resource.buffer_states;
        } else if (resource.pooled_image) {
            std::ranges::transform(resource.subresources, resource.pooled_image->states.begin(),
                                   &Subresource::state);
        }
    }
    for (SharedBlock& shared : blocks_) {
        shared.block.residents = std::move(shared.residents);
    }
}

} // namespace aurore::render_graph
