#pragma once

#include <aurore/render_graph/pass.hpp>
#include <aurore/render_graph/resource.hpp>
#include <aurore/render_graph/transient_pool.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/rhi/handles.hpp>
#include <aurore/rhi/sync.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace aurore::render_graph {

struct CompiledImageBarrier {
    GraphImageHandle image{};
    rhi::ImageSubresourceRange range{};
    rhi::ResourceState before = rhi::ResourceState::Undefined;
    rhi::ResourceState after = rhi::ResourceState::Undefined;
    bool discard = false;
};
struct CompiledBufferBarrier {
    GraphBufferHandle buffer{};
    rhi::ResourceState before = rhi::ResourceState::Undefined;
    rhi::ResourceState after = rhi::ResourceState::Undefined;
};
struct CompiledBarriers {
    std::vector<CompiledImageBarrier> images{};
    std::vector<CompiledBufferBarrier> buffers{};
    // What the resources that start here in aliased memory wait for.
    std::vector<rhi::AliasingBarrier> memory{};
};

// One scheduled pass: the barriers placed before it and the operations of its targets.
struct CompiledPass {
    std::size_t pass_index = 0;
    std::string name{};
    // TransientMode::Clobbered only: the memory of the resources that start here, filled before the
    // barriers, and what the fills wait for.
    std::vector<rhi::AliasingBarrier> clobber_barriers{};
    std::vector<rhi::BufferRange> clobbers{};
    CompiledBarriers barriers{};
    // On the async compute queue. `waits_for` is the last compiled pass of the other queue that
    // this one depends on and that its queue has not waited for yet; that pass `signals`.
    bool async = false;
    bool signals = false;
    std::optional<std::size_t> waits_for{};
    rhi::AttachmentOps color{};
    rhi::AttachmentOps auxiliary{};
    rhi::AttachmentOps depth{};
};

// One view's frame as a graph of passes (ADR-0006, ADR-0044 Decision 1). Declare the resources and
// the passes, compile(), execute(), then drop it: a graph is rebuilt every frame.
//
// Passes run in declaration order, which is also the order of successive writes and reads of one
// resource. AsyncCompute passes run beside the graphics passes they share no resource with. The one
// exception to the order: a pass that only reads a resource nothing has filled yet (a
// transient, or an import in the Undefined state) runs after every pass that writes it.
//
// Misuse throws std::logic_error naming the pass: a cycle, a read of contents nobody wrote, a usage
// that does not fit the pass kind, two conflicting uses of one image subresource or of one buffer
// in a pass.
// Not thread-safe.
class RenderGraph {
public:
    explicit RenderGraph(TransientPool& pool) : pool_(pool) {}
    ~RenderGraph();
    RenderGraph(const RenderGraph&) = delete;
    RenderGraph& operator=(const RenderGraph&) = delete;
    RenderGraph(RenderGraph&&) = delete;
    RenderGraph& operator=(RenderGraph&&) = delete;

    [[nodiscard]] GraphImageHandle import_image(std::string name, const ImportedImage& image);
    [[nodiscard]] GraphBufferHandle import_buffer(std::string name, const ImportedBuffer& buffer);
    // The current swapchain image, which the device hands over in ColorAttachmentWrite and takes
    // back in the same state (KI-0003).
    [[nodiscard]] GraphImageHandle import_swapchain_image();

    [[nodiscard]] GraphImageHandle create_image(std::string name, const TransientImageDesc& desc);
    [[nodiscard]] GraphBufferHandle create_buffer(std::string name,
                                                  const TransientBufferDesc& desc);

    // Keeps a transient resource beyond the graph, left in `final_state`. After execute() the
    // caller owns what image() or buffer() returns and destroys it through the device.
    void export_image(GraphImageHandle image, rhi::ResourceState final_state);
    void export_buffer(GraphBufferHandle buffer, rhi::ResourceState final_state);

    void add_pass(PassDesc desc);

    // Orders the passes, drops those whose results nothing uses, takes the transient resources
    // from the pool and derives the barriers and store operations. Call it once.
    void compile();

    // Records the compiled passes. Call it once, after compile().
    void execute(rhi::CommandList& cmd);

    // The RHI resource behind a handle, for pass callbacks. An imported resource is available at
    // once, a transient one after compile() unless every pass using it was dropped
    // (std::logic_error).
    [[nodiscard]] rhi::ImageHandle image(GraphImageHandle image) const;
    [[nodiscard]] rhi::BufferHandle buffer(GraphBufferHandle buffer) const;

    // The compiled schedule and the transitions to the declared final states.
    [[nodiscard]] const std::vector<CompiledPass>& compiled_passes() const noexcept {
        return compiled_;
    }
    [[nodiscard]] const CompiledBarriers& final_barriers() const noexcept {
        return final_barriers_;
    }

private:
    enum class ResourceKind : std::uint8_t { Image, SwapchainImage, Buffer };
    // One mip level of one layer, or a whole buffer, whose states are in buffer_states.
    struct Subresource {
        rhi::ResourceState state = rhi::ResourceState::Undefined;
        bool has_contents = false;
        // False until the swapchain image's first use: the device's own transition covers that.
        bool needs_sync = true;
        bool used = false; // by a pass of this graph, so far
    };
    // Where a transient lies in the graph's shared memory, and the compiled passes that bound its
    // life.
    struct Placement {
        std::size_t block = 0;
        std::uint64_t offset = 0;
        std::uint64_t size = 0;
        std::size_t first_pass = 0;
        std::size_t last_pass = 0;
        // Later than first_pass for a resource of an async pass, which keeps its memory longer.
        std::size_t first_use = 0;
        // The states of the last uses of this memory. `aliased` when they went through another
        // resource, which only a memory barrier can wait for.
        std::vector<rhi::ResourceState> inherited{};
        bool aliased = false;
    };
    // Shared memory taken from the pool. `residents` becomes the block's when the graph executed.
    struct SharedBlock {
        TransientPool::Block block{};
        std::vector<TransientPool::Resident> residents{};
    };
    struct Resource {
        std::string name{};
        ResourceKind kind = ResourceKind::Image;
        std::uint32_t mip_levels = 1;
        std::uint32_t array_layers = 1;
        bool transient = false;
        // Usable on the async compute queue: a buffer, or an image with storage usage.
        bool any_queue = false;
        // The first compiled pass that uses it.
        std::optional<std::size_t> first_pass{};
        // Set for imported and exported resources: their contents outlive the graph.
        std::optional<rhi::ResourceState> final_state{};
        rhi::ImageHandle image{};
        rhi::BufferHandle buffer{};
        std::vector<Subresource> subresources{};
        // A buffer's last write, or every read since: the next write waits for all of them.
        std::vector<rhi::ResourceState> buffer_states{};
        // Transient resources: the description (the usage accumulates), and either their place in
        // shared memory or the pool's resource.
        std::optional<Placement> placement{};
        std::optional<TransientPool::Image> pooled_image{};
        std::optional<TransientPool::Buffer> pooled_buffer{};
        rhi::ImageDesc image_desc{};
        rhi::BufferDesc buffer_desc{};
    };
    // One use of a resource by a pass, targets included.
    struct Access {
        std::size_t resource = 0;
        rhi::ImageSubresourceRange range{};
        Usage usage = Usage::FragmentRead;
        bool reads = false;
        bool writes = false;
        // Replaces the whole range, so earlier contents do not matter.
        bool overwrites = false;
    };

    std::size_t add_resource(Resource resource, rhi::ResourceState initial_state);
    [[nodiscard]] std::size_t resource_index(std::uint64_t id, bool buffer) const;
    void export_resource(std::size_t index, rhi::ResourceState final_state);

    [[nodiscard]] std::vector<Access> collect_accesses(const PassDesc& pass) const;
    [[nodiscard]] std::vector<std::size_t>
    order_passes(const std::vector<std::vector<Access>>& accesses) const;
    void schedule(const std::vector<std::size_t>& order,
                  const std::vector<std::vector<Access>>& accesses);
    // Moves the AsyncCompute passes to their queue, with the waits between the queues.
    void assign_queues(const std::vector<std::vector<Access>>& accesses);
    void acquire_transients(const std::vector<std::vector<Access>>& accesses);
    // Shared memory (transient_memory.cpp): finds a place for every resource that has a Placement,
    // then starts and ends their lives while the barriers are derived.
    void place_transients();
    void start_lives(std::size_t pass_index);
    void end_lives(std::size_t pass_index);
    void wait_for_aliases(const Resource& resource, rhi::ResourceState after,
                          CompiledBarriers& barriers) const;
    void transition(std::size_t resource, const rhi::ImageSubresourceRange& range,
                    rhi::ResourceState after, bool discard, CompiledBarriers& barriers);
    // The barriers that pass `index` places a first use of `range` in: its own, or those of the
    // first pass that used another part of the image.
    [[nodiscard]] CompiledBarriers& first_use_barriers(std::size_t resource,
                                                       const rhi::ImageSubresourceRange& range,
                                                       std::size_t index);
    void transition_buffer(std::size_t resource, const std::vector<rhi::ResourceState>& after,
                           CompiledBarriers& barriers);
    void record_barriers(rhi::CommandList& cmd, const CompiledBarriers& barriers) const;
    void record_pass(rhi::CommandList& cmd, const CompiledPass& compiled) const;
    void begin_targets(rhi::CommandList& cmd, const PassDesc& pass,
                       const CompiledPass& compiled) const;

    TransientPool& pool_;
    std::vector<Resource> resources_;
    std::vector<SharedBlock> blocks_;
    std::vector<PassDesc> passes_;
    std::vector<CompiledPass> compiled_;
    CompiledBarriers final_barriers_;
    bool compiled_once_ = false;
    bool executed_ = false;
};

} // namespace aurore::render_graph
