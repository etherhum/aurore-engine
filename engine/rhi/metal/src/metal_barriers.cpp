#include "metal_barriers.hpp"

#include <cstddef>

namespace aurore::rhi {

namespace {

constexpr MTL::Stages kNone = 0;
constexpr MTL::Stages kCompute = MTL::StageDispatch | MTL::StageBlit;
// The groups of stages that wait on their own.
constexpr std::array<MTL::Stages, 3> kGroups{MTL::StageVertex, MTL::StageFragment, kCompute};

} // namespace

MTL::Stages stages_of(ResourceState state) noexcept {
    switch (state) {
    case ResourceState::Undefined:
    case ResourceState::PresentSrc:
        return kNone;
    // Metal fetches vertices, indices and indirect arguments in the vertex stage.
    case ResourceState::VertexBufferRead:
    case ResourceState::IndexBufferRead:
    case ResourceState::IndirectArgumentRead:
        return MTL::StageVertex;
    // Attachments are loaded, tested and stored in the fragment stage.
    case ResourceState::ColorAttachmentWrite:
    case ResourceState::DepthAttachmentWrite:
    case ResourceState::ShaderReadOnly:
        return MTL::StageFragment;
    case ResourceState::TransferSrc:
    case ResourceState::TransferDst:
    case ResourceState::ComputeWrite:
    case ResourceState::ComputeShaderReadOnly:
    case ResourceState::ComputeReadWrite:
        return kCompute;
    }
    return MTL::StageAll;
}

void MetalBarriers::add(std::span<const StateChange> changes) noexcept {
    const Waits earlier = waited_;
    for (const StateChange& change : changes) {
        MTL::Stages before = stages_of(change.before);
        // As with Vulkan: a color attachment waits for the passes before it even without contents.
        if (change.before == ResourceState::Undefined &&
            change.after == ResourceState::ColorAttachmentWrite) {
            before = MTL::StageFragment;
        }
        if (before == kNone) {
            continue;
        }
        MTL::Stages waits = before;
        for (std::size_t i = 0; i < kStages; ++i) {
            if ((before & kGroups.at(i)) != 0) {
                waits |= earlier.at(i);
            }
        }
        const MTL::Stages after = stages_of(change.after);
        for (std::size_t i = 0; i < kStages; ++i) {
            if ((after & kGroups.at(i)) != 0) {
                kept_.at(i) |= waits;
                waited_.at(i) |= waits;
                aliased_ = aliased_ || change.aliased;
            }
        }
    }
}

void MetalBarriers::add_full() noexcept {
    kept_.fill(MTL::StageAll);
    waited_.fill(MTL::StageAll);
    aliased_ = true;
}

void MetalBarriers::flush(MTL4::CommandEncoder& encoder, MTL::Stages in_encoder) noexcept {
    const MTL4::VisibilityOptions visibility =
        aliased_ ? MTL4::VisibilityOptionDevice | MTL4::VisibilityOptionResourceAlias
                 : MTL4::VisibilityOptionDevice;
    for (std::size_t i = 0; i < kStages; ++i) {
        const MTL::Stages waits = kept_.at(i);
        const MTL::Stages group = kGroups.at(i);
        if (waits == kNone) {
            continue;
        }
        encoder.barrierAfterQueueStages(waits, group, visibility);
        encoder.barrierAfterStages(waits, group, visibility);
        if ((waits & in_encoder) != 0 && (group & in_encoder) != 0) {
            encoder.barrierAfterEncoderStages(waits & in_encoder, group & in_encoder, visibility);
        }
    }
    kept_ = {};
    aliased_ = false;
}

void MetalBarriers::used(MTL::Stages stages) noexcept {
    for (std::size_t i = 0; i < kStages; ++i) {
        if ((stages & kGroups.at(i)) != 0) {
            waited_.at(i) = kNone;
        }
    }
}

MTL::Stages MetalBarriers::kept(MTL::Stages stage) const noexcept {
    MTL::Stages waits = kNone;
    for (std::size_t i = 0; i < kStages; ++i) {
        if ((stage & kGroups.at(i)) != 0) {
            waits |= kept_.at(i);
        }
    }
    return waits;
}

} // namespace aurore::rhi
