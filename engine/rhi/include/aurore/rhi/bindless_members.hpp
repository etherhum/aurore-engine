#pragma once

#include <aurore/rhi/descriptor.hpp>
#include <aurore/rhi/handles.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace aurore::rhi {

// The images of a bindless table by slot, shared by the backends (ADR-0043 Decision 2): Vulkan only
// needs the slots, while Metal keeps a residency set in step with the members. A removed slot is
// handed out again first. At most `capacity` images are members at a time.
class BindlessMembers {
public:
    explicit BindlessMembers(std::uint32_t capacity) noexcept : capacity_(capacity) {}

    // The slot `image` now occupies, or kInvalidBindlessIndex for an invalid image or a full table.
    [[nodiscard]] std::uint32_t add(ImageHandle image) {
        if (!image.valid()) {
            return kInvalidBindlessIndex;
        }
        if (!free_slots_.empty()) {
            const std::uint32_t slot = free_slots_.back();
            free_slots_.pop_back();
            images_[slot] = image;
            return slot;
        }
        if (images_.size() >= capacity_) {
            return kInvalidBindlessIndex;
        }
        images_.push_back(image);
        return static_cast<std::uint32_t>(images_.size() - 1);
    }

    // Returns false, changing nothing, for a slot that holds no image.
    bool remove(std::uint32_t slot) {
        if (!at(slot).valid()) {
            return false;
        }
        free_slots_.push_back(slot);
        images_[slot] = ImageHandle{};
        return true;
    }

    // The image in `slot`, invalid for an empty one.
    [[nodiscard]] ImageHandle at(std::uint32_t slot) const noexcept {
        return slot < images_.size() ? images_[slot] : ImageHandle{};
    }

    [[nodiscard]] std::uint32_t size() const noexcept {
        return static_cast<std::uint32_t>(images_.size() - free_slots_.size());
    }
    [[nodiscard]] std::uint32_t capacity() const noexcept {
        return capacity_;
    }
    [[nodiscard]] std::uint32_t free_count() const noexcept {
        return capacity_ - size();
    }

private:
    std::uint32_t capacity_;
    std::vector<ImageHandle> images_; // by slot; invalid = empty
    std::vector<std::uint32_t> free_slots_;
};

} // namespace aurore::rhi
