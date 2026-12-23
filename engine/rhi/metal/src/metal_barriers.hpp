#pragma once

#include <aurore/rhi/sync.hpp>

#include <array>
#include <span>

#include "metal_common.hpp"

namespace aurore::rhi {

struct StateChange {
    ResourceState before = ResourceState::Undefined;
    ResourceState after = ResourceState::Undefined;
    bool aliased = false; // the two uses may go through different resources
};

// The stages that access a resource in `state`; none for Undefined and PresentSrc. A copy may be a
// kernel of the backend, so the transfers are both.
[[nodiscard]] MTL::Stages stages_of(ResourceState state) noexcept;

// Gives barriers the meaning they have in the RHI: whatever is recorded after one waits for what
// was recorded before it. Metal differs in three ways.
// - A barrier belongs to an encoder, so one recorded between two encoders is kept for the next.
// - A consumer barrier only reaches its own encoder; a producer barrier reaches those that follow.
//   Every barrier is encoded as both.
// - Two barriers do not chain when nothing ran in the stage between them. The second one then names
//   the stages the first one waited for too.
//
// It outlives a command list, because the last barriers of a frame hold for the next one.
class MetalBarriers {
public:
    // The barriers of one batch do not order each other.
    void add(std::span<const StateChange> changes) noexcept;
    // All later work waits for all earlier work.
    void add_full() noexcept;
    // Encodes what is kept, before the next command of `encoder`. `in_encoder` holds the stages the
    // encoder may have used already.
    void flush(MTL4::CommandEncoder& encoder, MTL::Stages in_encoder) noexcept;
    // Work in `stages` was recorded, so it carries what they waited for.
    void used(MTL::Stages stages) noexcept;

    // What `stage` waits for in the next encoder.
    [[nodiscard]] MTL::Stages kept(MTL::Stages stage) const noexcept;

private:
    static constexpr std::size_t kStages = 3;
    using Waits = std::array<MTL::Stages, kStages>;

    Waits kept_{};
    // What each stage has waited for since it last ran.
    Waits waited_{};
    bool aliased_ = false;
};

} // namespace aurore::rhi
