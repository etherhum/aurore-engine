#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace aurore::rhi {

// Fence-gated deferred-deletion queue (spec 0004, resolves TD-0002).
//
// Problem: destroying a GPU resource (texture, buffer, pipeline)
// immediately when the RHI-level Device::destroy_*() call happens is
// unsafe under Aurore's frames-in-flight model — the resource may
// still be referenced by a command buffer that has been submitted but
// not yet finished executing on the GPU (or is still being recorded
// for the current frame). Bindless descriptor slot reuse makes this
// especially dangerous: a freed slot can be immediately re-allocated
// to a new texture while the GPU is still reading the old one through
// that same slot index.
//
// Fix: instead of destroying immediately, callers schedule a
// type-erased destroy callback here. It only actually runs once
// enough frames have advanced that every command buffer which could
// have referenced the resource is guaranteed to have finished
// executing (see plan.md's "Why frames_to_wait = kMaxFramesInFlight,
// not +1" for the exact reasoning tied to this project's frame
// orchestration).
//
// This class is deliberately Vulkan-free (no VkDevice, no Vulkan
// types at all — just std::function, std::vector, integers) so it is
// independently unit-testable without a real GPU/instance, per spec
// 0004 R7. It mirrors the precedent set by BindlessSlotAllocator
// (vulkan_descriptors.hpp): Vulkan-adjacent file location, Vulkan-free
// content.
class DeferredDeletionQueue {
public:
    // `frames_to_wait` is normally VulkanFrameContext::kMaxFramesInFlight.
    explicit DeferredDeletionQueue(std::uint32_t frames_to_wait)
        : frames_to_wait_(frames_to_wait) {}

    // Schedules `destroy_fn` to run once the current frame slot has
    // cycled back around `frames_to_wait_` times from now.
    void schedule(std::function<void()> destroy_fn) {
        pending_.push_back(Entry{
            .eligible_at_frame = current_frame_ + frames_to_wait_,
            .destroy_fn = std::move(destroy_fn),
        });
    }

    // Called once per frame, at the "safe point" (immediately after
    // that frame slot's in-flight fence has been waited on). Advances
    // the internal frame counter first, then runs (and removes) every
    // entry whose eligible frame has been reached.
    void advance_frame_and_flush() {
        ++current_frame_;

        std::vector<Entry> remaining;
        remaining.reserve(pending_.size());
        for (auto& entry : pending_) {
            if (entry.eligible_at_frame <= current_frame_) {
                entry.destroy_fn();
            } else {
                remaining.push_back(std::move(entry));
            }
        }
        pending_ = std::move(remaining);
    }

    // Called once at final shutdown (Device::wait_idle() or
    // equivalent) — runs every remaining pending entry unconditionally,
    // regardless of eligibility. Safe to call because the caller is
    // expected to guarantee no GPU work is in flight at all at that
    // point (e.g. after vkDeviceWaitIdle()).
    void flush_all() {
        for (auto& entry : pending_) {
            entry.destroy_fn();
        }
        pending_.clear();
    }

private:
    struct Entry {
        std::uint64_t eligible_at_frame;
        std::function<void()> destroy_fn;
    };

    std::uint64_t current_frame_ = 0;
    std::uint32_t frames_to_wait_;
    std::vector<Entry> pending_;
};

} // namespace aurore::rhi
