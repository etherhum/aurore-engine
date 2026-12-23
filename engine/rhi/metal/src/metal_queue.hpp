#pragma once

#include <QuartzCore/QuartzCore.hpp>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <string>

#include "metal_common.hpp"

namespace aurore::rhi {

// The device's one queue and its timeline (ADR-0051 Decisions 2 and 4). Every submission signals
// the next value of a shared event: frame slots, uploads and destructions wait for a value instead
// of a fence.
class MetalQueue {
public:
    explicit MetalQueue(MTL::Device& device);
    // Metal's completion handlers may still run after the queue: they own what they touch.
    ~MetalQueue() = default;
    MetalQueue(const MetalQueue&) = delete;
    MetalQueue& operator=(const MetalQueue&) = delete;
    MetalQueue(MetalQueue&&) = delete;
    MetalQueue& operator=(MetalQueue&&) = delete;

    void add_residency(const MTL::ResidencySet& set) {
        queue_->addResidencySet(&set);
    }
    void remove_residency(const MTL::ResidencySet& set) {
        queue_->removeResidencySet(&set);
    }

    // Runs `commands` in order after all earlier work and returns the value that marks their end. A
    // `drawable` is waited for and presented. Throws DeviceLostError for a lost device.
    std::uint64_t submit(std::span<const MTL4::CommandBuffer* const> commands,
                         const CA::MetalDrawable* drawable = nullptr);

    // The value of the last submission, and the last value the GPU reached.
    [[nodiscard]] std::uint64_t submitted() const noexcept {
        return submitted_;
    }
    [[nodiscard]] std::uint64_t completed() const {
        return timeline_->signaledValue();
    }

    // Blocks until the GPU reaches `value`. Throws DeviceLostError if it fails instead.
    void wait(std::uint64_t value) const;
    // The same for every submission, and until Metal has reported on each: validation messages are
    // in the log by then.
    void wait_idle() const;

    // Metal has no event for a lost device. A submission that fails (a hang, an exhausted memory, a
    // revoked access) leaves undefined contents behind, so the device counts as lost from then on.
    void require_alive() const;
    void report_failure(const std::string& reason) const {
        status_->fail(reason);
    }

private:
    // Shared with the completion handlers, which run on Metal's thread.
    struct Status {
        std::mutex mutex;
        std::condition_variable reported;
        std::int64_t outstanding = 0; // submissions Metal has not reported on
        std::string failure;          // the first one, empty while the device lives

        void fail(const std::string& reason);
        [[nodiscard]] bool failed();
    };

    Ref<MTL4::CommandQueue> queue_;
    Ref<MTL::SharedEvent> timeline_;
    std::shared_ptr<Status> status_;
    std::uint64_t submitted_ = 0;
};

// Starts a new recording into `commands`, whose last submission the GPU has finished with.
// `allocator` gives its memory back.
//
// Under shader validation `commands` becomes a new object. Metal's checks keep an unowned pointer
// to every heap that was resident at a command buffer's last submission, and read it at the next
// one, after the heap is gone (seen on macOS 27.3; a new command buffer has no such list).
void begin_recording(MTL::Device& device, MTL4::CommandAllocator& allocator,
                     Ref<MTL4::CommandBuffer>& commands);

} // namespace aurore::rhi
