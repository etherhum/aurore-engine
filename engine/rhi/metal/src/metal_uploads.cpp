#include "metal_uploads.hpp"

#include <algorithm>
#include <cstring>

namespace aurore::rhi {

namespace {

// A copy to a texture needs a multiple of its texel size: 16 bytes at most.
constexpr std::size_t kAlignment = 16;

constexpr std::size_t aligned(std::size_t offset) {
    return (offset + kAlignment - 1) / kAlignment * kAlignment;
}

} // namespace

MetalUploads::MetalUploads(MTL::Device& device, MetalQueue& queue, MetalResidency& residency)
    : device_(device), queue_(queue), residency_(residency) {}

MetalUploads::~MetalUploads() {
    // Metal refuses to free a command buffer with an open encoder.
    if (encoder_) {
        close();
    }
}

Ref<MTL::Buffer> MetalUploads::create_staging(std::size_t size) {
    auto buffer = own(device_.newBuffer(size, MTL::ResourceStorageModeShared |
                                                  MTL::ResourceHazardTrackingModeUntracked),
                      "staging buffer");
    residency_.add(buffer.get());
    return buffer;
}

void MetalUploads::reclaim(Staging& staging) {
    if (staging.pending) {
        flush();
    }
    queue_.wait(staging.value);
    staging.used = 0;
}

MetalUploads::Staging& MetalUploads::block_for(std::size_t size) {
    if (aligned(blocks_.at(block_).used) + size > kBlockBytes) {
        const std::size_t next = (block_ + 1) % kBlocks;
        reclaim(blocks_.at(next));
        block_ = next;
    }
    Staging& block = blocks_.at(block_);
    if (!block.buffer) {
        block.buffer = create_staging(kBlockBytes);
    }
    return block;
}

MetalUploads::Staging& MetalUploads::large(std::size_t size) {
    reclaim(large_);
    release(large_.value);
    large_.buffer = create_staging(size);
    return large_;
}

MetalUploads::Staged MetalUploads::stage(const void* data, std::size_t size) {
    Staging& staging = size > kBlockBytes ? large(size) : block_for(size);
    MTL4::ComputeCommandEncoder& copy = encoder();
    const std::size_t offset = aligned(staging.used);
    std::memcpy(static_cast<std::byte*>(staging.buffer->contents()) + offset, data, size);
    staging.used = offset + size;
    staging.pending = true;
    return {.copy = copy, .buffer = *staging.buffer.get(), .offset = offset};
}

MTL4::ComputeCommandEncoder& MetalUploads::encoder() {
    if (encoder_) {
        // Two uploads may write the same bytes: the later call wins.
        encoder_->barrierAfterEncoderStages(MTL::StageBlit, MTL::StageBlit,
                                            MTL4::VisibilityOptionDevice);
        return *encoder_.get();
    }
    const std::uint64_t completed = queue_.completed();
    const auto idle = std::ranges::find_if(
        batches_, [completed](const Batch& batch) { return batch.value <= completed; });
    open_ = static_cast<std::size_t>(idle - batches_.begin());
    if (idle == batches_.end()) {
        batches_.push_back({.allocator = own(device_.newCommandAllocator(), "command allocator"),
                            .commands = own(device_.newCommandBuffer(), "command buffer")});
    }
    Batch& batch = batches_.at(open_);
    begin_recording(device_, *batch.allocator.get(), batch.commands);
    encoder_ = NS::RetainPtr(batch.commands->computeCommandEncoder());
    encoder_->barrierAfterQueueStages(MTL::StageAll, MTL::StageBlit, MTL4::VisibilityOptionDevice);
    return *encoder_.get();
}

void MetalUploads::close() {
    encoder_->barrierAfterStages(MTL::StageBlit, MTL::StageAll, MTL4::VisibilityOptionDevice);
    encoder_->endEncoding();
    encoder_.reset();
    batches_.at(open_).commands->endCommandBuffer();
}

void MetalUploads::flush() {
    if (!encoder_) {
        return;
    }
    close();
    residency_.commit();
    Batch& batch = batches_.at(open_);
    const MTL4::CommandBuffer* const commands = batch.commands.get();
    batch.value = queue_.submit({&commands, 1});
    const auto submitted = [&batch](Staging& staging) {
        if (staging.pending) {
            staging.pending = false;
            staging.value = batch.value;
        }
    };
    std::ranges::for_each(blocks_, submitted);
    submitted(large_);
}

void MetalUploads::release(std::uint64_t completed) {
    if (large_.buffer && !large_.pending && large_.value <= completed) {
        residency_.remove(large_.buffer.get());
        large_.buffer.reset();
        large_.used = 0;
    }
}

} // namespace aurore::rhi
