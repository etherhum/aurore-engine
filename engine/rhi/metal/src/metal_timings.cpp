#include "metal_timings.hpp"

#include <cstring>
#include <string>

namespace aurore::rhi {

namespace {

constexpr NS::UInteger kEntries = NS::UInteger{2} * MetalTimings::kMaxLabels;

} // namespace

MetalTimings::MetalTimings(MTL::Device& device, std::uint32_t slots)
    : slots_(slots),
      milliseconds_per_tick_(1000.0 / static_cast<double>(device.queryTimestampFrequency())) {
    const auto desc = make_descriptor<MTL4::CounterHeapDescriptor>();
    desc->setType(MTL4::CounterHeapTypeTimestamp);
    desc->setCount(kEntries);
    for (Slot& slot : slots_) {
        NS::Error* error = nullptr;
        MTL4::CounterHeap* const heap = device.newCounterHeap(desc.get(), &error);
        slot.heap = own(heap, "counter heap", error);
    }
}

void MetalTimings::begin_frame(std::uint32_t slot) {
    current_ = &slots_.at(slot);
    current_->heap->invalidateCounterRange(NS::Range(0, kEntries)); // an unwritten entry reads 0
    current_->labels.clear();
    current_->value = 0;
    open_.clear();
    skipped_ = 0;
    frame_groups_ = 0;
    rendering_groups_ = 0;
}

void MetalTimings::begin_label(MTL4::CommandBuffer& commands, MTL4::RenderCommandEncoder* rendering,
                               std::string_view name) {
    std::vector<GpuPassTiming>& labels = current_->labels;
    if (labels.size() >= kMaxLabels) {
        ++skipped_;
        return;
    }
    const auto label = static_cast<std::uint32_t>(labels.size());
    labels.push_back({.name = std::string(name), .milliseconds = std::nullopt});
    open_.push_back({.label = label, .in_rendering = rendering != nullptr});
    const NS::String* const text =
        NS::String::string(labels.back().name.c_str(), NS::UTF8StringEncoding);
    if (rendering != nullptr) {
        rendering->pushDebugGroup(text);
        ++rendering_groups_;
        return;
    }
    commands.pushDebugGroup(text);
    ++frame_groups_;
    commands.writeTimestampIntoHeap(current_->heap.get(), NS::UInteger{2} * label);
}

void MetalTimings::end_label(MTL4::CommandBuffer& commands,
                             MTL4::RenderCommandEncoder* rendering) noexcept {
    if (skipped_ != 0) {
        --skipped_;
        return;
    }
    if (open_.empty()) {
        return;
    }
    const Open label = open_.back();
    open_.pop_back();
    if (label.in_rendering) {
        // Its rendering may have ended before it, and its group with it.
        if (rendering != nullptr && rendering_groups_ != 0) {
            rendering->popDebugGroup();
            --rendering_groups_;
        }
    } else if (rendering == nullptr) {
        commands.writeTimestampIntoHeap(current_->heap.get(), (NS::UInteger{2} * label.label) + 1);
        commands.popDebugGroup();
        --frame_groups_;
    }
}

void MetalTimings::end_rendering(MTL4::RenderCommandEncoder& rendering) noexcept {
    for (; rendering_groups_ != 0; --rendering_groups_) {
        rendering.popDebugGroup();
    }
}

void MetalTimings::end_frame(MTL4::CommandBuffer& commands) noexcept {
    for (; frame_groups_ != 0; --frame_groups_) {
        commands.popDebugGroup();
    }
}

void MetalTimings::submitted(std::uint64_t value) noexcept {
    current_->value = value;
}

std::span<const GpuPassTiming> MetalTimings::collect(std::uint64_t completed) {
    Slot* latest = nullptr;
    for (Slot& slot : slots_) {
        if (slot.value > collected_ && slot.value <= completed &&
            (latest == nullptr || slot.value > latest->value)) {
            latest = &slot;
        }
    }
    if (latest == nullptr) {
        return completed_;
    }
    collected_ = latest->value;
    completed_.swap(latest->labels);
    latest->labels.clear();
    const std::size_t entries = 2 * completed_.size();
    const NS::Data* const data =
        entries != 0 ? latest->heap->resolveCounterRange(NS::Range(0, entries)) : nullptr;
    if (data == nullptr || data->length() < entries * sizeof(std::uint64_t)) {
        return completed_;
    }
    std::vector<std::uint64_t> ticks(entries);
    std::memcpy(ticks.data(), data->bytes(), entries * sizeof(std::uint64_t));
    for (std::size_t i = 0; i < completed_.size(); ++i) {
        const std::uint64_t start = ticks[2 * i];
        const std::uint64_t end = ticks[(2 * i) + 1];
        if (start != 0 && end >= start) {
            completed_[i].milliseconds = static_cast<double>(end - start) * milliseconds_per_tick_;
        }
    }
    return completed_;
}

} // namespace aurore::rhi
