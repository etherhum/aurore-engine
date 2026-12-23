#pragma once

#include <aurore/rhi/device.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "metal_common.hpp"

namespace aurore::rhi {

// The labels of a frame, as debug groups and as GPU durations. A label starts once all work before
// it has ended and lasts until its own has, so the labels of a frame never count the same time
// twice, even where the GPU overlaps two passes.
//
// Inside a rendering the GPU shades tile by tile, where the time of a few draws means nothing: such
// a label is only a debug group, without a duration.
class MetalTimings {
public:
    static constexpr std::uint32_t kMaxLabels = 64;

    MetalTimings(MTL::Device& device, std::uint32_t slots);

    // The GPU has finished with the last frame of `slot`.
    void begin_frame(std::uint32_t slot);
    // `rendering` is the open one, if any. Without one, no encoder is open.
    void begin_label(MTL4::CommandBuffer& commands, MTL4::RenderCommandEncoder* rendering,
                     std::string_view name);
    // Also for a label that an exception ends early.
    void end_label(MTL4::CommandBuffer& commands, MTL4::RenderCommandEncoder* rendering) noexcept;
    // Metal wants every debug group closed before its encoder or its command buffer.
    void end_rendering(MTL4::RenderCommandEncoder& rendering) noexcept;
    void end_frame(MTL4::CommandBuffer& commands) noexcept;
    // `value` of the timeline ends the frame that was recorded.
    void submitted(std::uint64_t value) noexcept;

    // The labels of the latest frame whose value is at most `completed`.
    [[nodiscard]] std::span<const GpuPassTiming> collect(std::uint64_t completed);

private:
    struct Slot {
        Ref<MTL4::CounterHeap> heap; // the start and the end of each label
        std::vector<GpuPassTiming> labels;
        std::uint64_t value = 0; // 0: nothing to read
    };
    struct Open {
        std::uint32_t label = 0;
        bool in_rendering = false;
    };

    std::vector<Slot> slots_;
    Slot* current_ = nullptr;
    std::vector<Open> open_;
    std::uint32_t skipped_ = 0; // open labels beyond kMaxLabels
    std::uint32_t frame_groups_ = 0;
    std::uint32_t rendering_groups_ = 0;
    double milliseconds_per_tick_;
    std::uint64_t collected_ = 0;
    std::vector<GpuPassTiming> completed_;
};

} // namespace aurore::rhi
