#pragma once

#include <cstddef>
#include <memory>

namespace aurore::core {

// A simple linear/arena allocator intended to be reset once per frame.
// Not thread-safe: each thread that needs frame-scoped allocations should
// own its own FrameAllocator (or access must be externally synchronized).
//
// Spec 0001-platform-layer, R5.
class FrameAllocator {
public:
    explicit FrameAllocator(std::size_t capacity_bytes)
        : buffer_(std::make_unique<std::byte[]>(capacity_bytes)), capacity_(capacity_bytes) {}

    FrameAllocator(const FrameAllocator&) = delete;
    FrameAllocator& operator=(const FrameAllocator&) = delete;
    FrameAllocator(FrameAllocator&&) = default;
    FrameAllocator& operator=(FrameAllocator&&) = default;
    ~FrameAllocator() = default;

    // Returns aligned storage of `size` bytes carved out of this frame's
    // arena, or nullptr if the arena is exhausted. The returned pointer is
    // valid only until the next reset().
    [[nodiscard]] void* allocate(std::size_t size,
                                 std::size_t alignment = alignof(std::max_align_t)) {
        const std::size_t base = reinterpret_cast<std::size_t>(buffer_.get()) + offset_;
        const std::size_t aligned = (base + (alignment - 1)) & ~(alignment - 1);
        const std::size_t padding = aligned - base;
        const std::size_t needed = padding + size;

        if (offset_ + needed > capacity_) {
            return nullptr;
        }

        std::byte* ptr = buffer_.get() + offset_ + padding;
        offset_ += needed;
        return ptr;
    }

    // Resets the arena to empty. Must be called once per frame (typically
    // at the start of a new frame) — nothing allocated from this arena
    // remains valid after this call.
    void reset() noexcept {
        offset_ = 0;
    }

    [[nodiscard]] std::size_t used() const noexcept {
        return offset_;
    }
    [[nodiscard]] std::size_t capacity() const noexcept {
        return capacity_;
    }

private:
    std::unique_ptr<std::byte[]> buffer_;
    std::size_t capacity_;
    std::size_t offset_ = 0;
};

} // namespace aurore::core
