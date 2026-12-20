#pragma once

#include <aurore/rhi/device.hpp>
#include <aurore/rhi/sync.hpp>
#include <aurore/rhi/types.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace aurore::render_graph {

// How the transient resources of a graph get their memory.
enum class TransientMode : std::uint8_t {
    Aliased,   // resources whose passes do not overlap in time share memory
    Pooled,    // debugging: each resource has memory of its own, reused by later graphs
    Clobbered, // debugging: Aliased, and the memory is filled with NaNs before each first use
};

// "aliased", "pooled" or "clobbered".
[[nodiscard]] std::optional<TransientMode> parse_transient_mode(std::string_view text) noexcept;
[[nodiscard]] std::string_view transient_mode_name(TransientMode mode) noexcept;

// The transient memory of one frame, in bytes.
struct TransientMemory {
    std::uint64_t requested_bytes = 0; // the sum over the transients of every graph of the frame
    std::uint64_t allocated_bytes = 0; // what the pool held at the end of the frame
};

// Keeps the transient resources and memory of past graphs and hands them to later ones (ADR-0044
// Decision 1). Successive graphs of one frame may reuse them: all work is on one queue, and the
// recorded states order each use after the last one. Not thread-safe; it outlives its graphs and
// the device outlives it.
class TransientPool {
public:
    struct Image {
        rhi::ImageDesc desc{};
        rhi::ImageHandle handle{};
        // The state of the last use of each layer.
        std::vector<rhi::ResourceState> states{};
        std::uint64_t size = 0;
        std::uint32_t idle_frames = 0;
    };
    struct Buffer {
        rhi::BufferDesc desc{};
        rhi::BufferHandle handle{};
        // Its last write, or every read since; empty before its first use.
        std::vector<rhi::ResourceState> states{};
        std::uint64_t size = 0;
        std::uint32_t idle_frames = 0;
    };

    // The last use of a part of a block: the next resource placed over it waits for `states`.
    struct Resident {
        std::uint64_t offset = 0;
        std::uint64_t size = 0;
        rhi::ImageHandle image{};
        rhi::BufferHandle buffer{};
        std::vector<rhi::ResourceState> states{};
    };
    template <typename Desc, typename Handle> struct Placed {
        Desc desc{};
        std::uint64_t offset = 0;
        Handle handle{};
        std::uint32_t idle_frames = 0;
    };
    // Memory shared by resources of one graph after another, and the resources placed in it.
    struct Block {
        rhi::MemoryHandle memory{};
        std::uint64_t size = 0;
        std::uint64_t alignment = 1;
        std::uint32_t memory_types = 0;
        std::vector<Placed<rhi::ImageDesc, rhi::ImageHandle>> images{};
        std::vector<Placed<rhi::BufferDesc, rhi::BufferHandle>> buffers{};
        std::vector<Resident> residents{};
        std::uint32_t idle_frames = 0;
    };

    // The number of begin_frame() calls an unused resource survives.
    static constexpr std::uint32_t kRetainedFrames = 3;

    // `async_compute` lets the graphs run AsyncCompute passes on the device's second queue.
    explicit TransientPool(rhi::Device& device, TransientMode mode = TransientMode::Aliased,
                           bool async_compute = true)
        : device_(device), mode_(mode),
          async_compute_(async_compute && device.capabilities().async_compute) {}
    ~TransientPool();
    TransientPool(const TransientPool&) = delete;
    TransientPool& operator=(const TransientPool&) = delete;
    TransientPool(TransientPool&&) = delete;
    TransientPool& operator=(TransientPool&&) = delete;

    // Once per frame: destroys what no recent graph used, such as the targets of an old size.
    void begin_frame();

    [[nodiscard]] TransientMode mode() const noexcept {
        return mode_;
    }
    [[nodiscard]] bool async_compute() const noexcept {
        return async_compute_;
    }
    // The frame that the last begin_frame() ended.
    [[nodiscard]] TransientMemory last_frame_memory() const noexcept {
        return last_frame_;
    }

    // A free resource of exactly this description, or a new one. Throws std::runtime_error when
    // the device cannot create it.
    [[nodiscard]] Image acquire(const rhi::ImageDesc& desc);
    [[nodiscard]] Buffer acquire(const rhi::BufferDesc& desc);
    void release(Image image);
    void release(Buffer buffer);
    // An exported resource leaves the pool: the caller of the graph owns it.
    void forget(const Image& image) noexcept;
    void forget(const Buffer& buffer) noexcept;

    // What a resource of this description takes, counted in the frame's requested bytes.
    template <typename Desc> [[nodiscard]] rhi::MemoryRequirements request(const Desc& desc) {
        const rhi::MemoryRequirements needs = device_.memory_requirements(desc);
        requested_bytes_ += needs.size;
        return needs;
    }
    // The largest free block that fits `needs`, or a new one of exactly that size. Throws
    // std::runtime_error when the device cannot create it.
    [[nodiscard]] Block acquire_block(const rhi::MemoryRequirements& needs);
    void release(Block block);
    // The resource of this description at `offset` of a block, created on first use.
    [[nodiscard]] rhi::ImageHandle place(Block& block, const rhi::ImageDesc& desc,
                                         std::uint64_t offset);
    [[nodiscard]] rhi::BufferHandle place(Block& block, const rhi::BufferDesc& desc,
                                          std::uint64_t offset);
    // The buffer that overwrites a whole block (TransientMode::Clobbered), and what it needs.
    [[nodiscard]] static rhi::BufferDesc clobber_buffer(std::uint64_t size) noexcept {
        return {.size = static_cast<std::size_t>(size), .usage = rhi::BufferUsage::TransferDst};
    }
    [[nodiscard]] rhi::MemoryRequirements clobber_requirements(std::uint64_t size) const {
        return device_.memory_requirements(clobber_buffer(size));
    }

private:
    void destroy(const Block& block);

    rhi::Device& device_;
    TransientMode mode_;
    bool async_compute_;
    std::vector<Image> images_;
    std::vector<Buffer> buffers_;
    std::vector<Block> blocks_;
    std::uint64_t allocated_bytes_ = 0; // held by the pool and by its graphs
    std::uint64_t requested_bytes_ = 0;
    TransientMemory last_frame_;
};

} // namespace aurore::render_graph
