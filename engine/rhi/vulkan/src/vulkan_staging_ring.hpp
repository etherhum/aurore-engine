#pragma once

#include <cstdint>
#include <deque>
#include <optional>

namespace aurore::rhi {

// The space bookkeeping of the upload service's staging ring (ADR-0043 Decision 6). Vulkan-free,
// like DeferredDeletionQueue, so it is unit-tested without a GPU.
//
// Space is handed out in order and given back in the same order: allocate() marks a range as
// pending, submitted(value) ties every pending range to the timeline value whose submission reads
// it, and release(completed) frees the ranges of every value that has passed.
class StagingRing {
public:
    explicit StagingRing(std::uint64_t capacity) noexcept : capacity_(capacity) {}

    // The offset of `size` contiguous bytes, or nullopt when they do not fit now. An empty ring
    // always fits a size of 1 to capacity(). `alignment` is at least 1.
    [[nodiscard]] std::optional<std::uint64_t> allocate(std::uint64_t size,
                                                        std::uint64_t alignment) {
        if (size == 0 || size > capacity_) {
            return std::nullopt;
        }
        if (head_ == tail_) {
            head_ = tail_ = submitted_end_ = 0;
        }
        const std::uint64_t lap = head_ - head_ % capacity_;
        const std::uint64_t position = head_ % capacity_;
        std::uint64_t offset = (position + alignment - 1) / alignment * alignment;
        std::uint64_t start = lap + offset;
        if (offset > capacity_ - size) { // the end of the ring is too short: skip it
            offset = 0;
            start = lap + capacity_;
        }
        if (start + size - tail_ > capacity_) {
            return std::nullopt;
        }
        head_ = start + size;
        return offset;
    }

    // Whether a range was allocated since the last submitted().
    [[nodiscard]] bool has_pending() const noexcept {
        return head_ != submitted_end_;
    }

    // The submission that signals `value` (increasing from call to call) reads every pending range.
    void submitted(std::uint64_t value) {
        if (has_pending()) {
            regions_.push_back({.end = head_, .value = value});
            submitted_end_ = head_;
        }
    }

    void release(std::uint64_t completed) noexcept {
        while (!regions_.empty() && regions_.front().value <= completed) {
            tail_ = regions_.front().end;
            regions_.pop_front();
        }
    }

    // The value to wait for before any more space is released.
    [[nodiscard]] std::optional<std::uint64_t> oldest_value() const noexcept {
        return regions_.empty() ? std::nullopt : std::optional(regions_.front().value);
    }

    [[nodiscard]] std::uint64_t capacity() const noexcept {
        return capacity_;
    }

private:
    struct Region {
        std::uint64_t end;
        std::uint64_t value;
    };

    std::uint64_t capacity_;
    // Positions that only grow while the ring is in use; the offset is the position modulo the
    // capacity. tail_ <= submitted_end_ <= head_ <= tail_ + capacity_.
    std::uint64_t head_ = 0;
    std::uint64_t tail_ = 0;
    std::uint64_t submitted_end_ = 0;
    std::deque<Region> regions_;
};

} // namespace aurore::rhi
