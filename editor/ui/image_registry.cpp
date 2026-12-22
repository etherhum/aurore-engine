#include "image_registry.hpp"

#include <limits>
#include <stdexcept>

namespace aurore::editor::ui {

namespace {

constexpr int kGenerationShift = 32;

[[nodiscard]] ImageToken make_token(std::uint32_t index, std::uint32_t generation) {
    return (ImageToken{generation} << kGenerationShift) | (ImageToken{index} + 1);
}

} // namespace

ImageToken ImageRegistry::add(const rhi::SampledTextureView& view) {
    std::uint32_t index = 0;
    if (!free_.empty()) {
        index = free_.back();
        free_.pop_back();
    } else {
        // The low half holds index + 1, so the last 32-bit index is never handed out.
        if (slots_.size() >= std::numeric_limits<std::uint32_t>::max()) {
            throw std::length_error("ImageRegistry: no token left");
        }
        index = static_cast<std::uint32_t>(slots_.size());
        slots_.emplace_back();
    }
    Slot& slot = slots_[index];
    slot.view = view;
    slot.live = true;
    ++live_;
    return make_token(index, slot.generation);
}

const ImageRegistry::Slot* ImageRegistry::live_slot(ImageToken token) const {
    const auto low = static_cast<std::uint32_t>(token);
    const auto generation = static_cast<std::uint32_t>(token >> kGenerationShift);
    if (low == 0 || low > slots_.size()) {
        return nullptr;
    }
    const Slot& slot = slots_[low - 1];
    return slot.live && slot.generation == generation ? &slot : nullptr;
}

bool ImageRegistry::update(ImageToken token, const rhi::SampledTextureView& view) {
    const Slot* slot = live_slot(token);
    if (slot == nullptr) {
        return false;
    }
    slots_[static_cast<std::size_t>(slot - slots_.data())].view = view;
    return true;
}

bool ImageRegistry::remove(ImageToken token) {
    const Slot* found = live_slot(token);
    if (found == nullptr) {
        return false;
    }
    const auto index = static_cast<std::uint32_t>(found - slots_.data());
    Slot& slot = slots_[index];
    slot.live = false;
    slot.view = {};
    // A wrapped generation restarts at 1, as a new slot does.
    slot.generation =
        slot.generation == std::numeric_limits<std::uint32_t>::max() ? 1U : slot.generation + 1;
    free_.push_back(index);
    --live_;
    return true;
}

std::optional<rhi::SampledTextureView> ImageRegistry::find(ImageToken token) const {
    if (const Slot* slot = live_slot(token)) {
        return slot->view;
    }
    return std::nullopt;
}

} // namespace aurore::editor::ui
