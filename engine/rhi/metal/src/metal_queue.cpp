#include "metal_queue.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/rhi/error.hpp>

#include "metal_validation.hpp"

namespace aurore::rhi {

namespace {

// How often a wait looks for a failure, which may leave the value it waits for unsignalled.
constexpr std::uint64_t kFailurePollMs = 100;

} // namespace

void MetalQueue::Status::fail(const std::string& reason) {
    const std::scoped_lock lock(mutex);
    if (failure.empty()) {
        failure = reason;
        AURORE_LOG_FATAL("RHI", "The GPU failed, the device is lost: {}", reason);
    }
}

bool MetalQueue::Status::failed() {
    const std::scoped_lock lock(mutex);
    return !failure.empty();
}

MetalQueue::MetalQueue(MTL::Device& device)
    : queue_(own(device.newMTL4CommandQueue(), "Metal 4 command queue")),
      timeline_(own(device.newSharedEvent(), "shared event")), status_(std::make_shared<Status>()) {
}

std::uint64_t MetalQueue::submit(std::span<const MTL4::CommandBuffer* const> commands,
                                 const CA::MetalDrawable* drawable) {
    require_alive();
    const auto options = make_descriptor<MTL4::CommitOptions>();
    options->addFeedbackHandler([status = status_](MTL4::CommitFeedback* feedback) {
        if (const NS::Error* const error = feedback->error(); error != nullptr) {
            status->fail(error_text(error));
        }
        const std::scoped_lock lock(status->mutex);
        --status->outstanding;
        status->reported.notify_all();
    });
    if (drawable != nullptr) {
        queue_->wait(drawable);
    }
    queue_->commit(commands.data(), commands.size(), options.get());
    {
        // After the commit: Metal's validation can raise an exception in it, and then reports
        // nothing. The report may come first, so the count may pass through -1.
        const std::scoped_lock lock(status_->mutex);
        ++status_->outstanding;
    }
    queue_->signalEvent(timeline_.get(), ++submitted_);
    if (drawable != nullptr) {
        queue_->signalDrawable(drawable);
        const_cast<CA::MetalDrawable*>(drawable)->present(); // metal-cpp's present() is not const
    }
    return submitted_;
}

void MetalQueue::wait(std::uint64_t value) const {
    while (!timeline_->waitUntilSignaledValue(value, kFailurePollMs)) {
        require_alive();
    }
    require_alive();
}

void MetalQueue::wait_idle() const {
    wait(submitted_);
    std::unique_lock lock(status_->mutex);
    status_->reported.wait(lock, [this] { return status_->outstanding == 0; });
    lock.unlock();
    require_alive();
}

void MetalQueue::require_alive() const {
    if (status_->failed()) {
        throw DeviceLostError("The GPU failed in an earlier submission: the device is lost");
    }
}

void begin_recording(MTL::Device& device, MTL4::CommandAllocator& allocator,
                     Ref<MTL4::CommandBuffer>& commands) {
    static const bool renew = shader_validation_requested();
    if (renew) {
        commands = own(device.newCommandBuffer(), "command buffer");
    }
    allocator.reset();
    commands->beginCommandBuffer(&allocator);
}

} // namespace aurore::rhi
