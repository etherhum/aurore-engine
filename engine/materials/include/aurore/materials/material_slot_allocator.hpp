#pragma once

#include <cstdint>
#include <vector>

namespace aurore::materials {

// Simple free-list-on-top-of-a-counter slot allocator, Vulkan-free and
// independently unit-testable (spec 0006, T003) - hands out indices
// into the engine's single fixed-capacity material parameter storage
// buffer (kMaxMaterials, engine/rhi/vulkan/src/vulkan_descriptors.hpp).
//
// This is a direct copy of aurore::rhi::BindlessSlotAllocator's exact
// logic (engine/rhi/vulkan/src/vulkan_descriptors.hpp), duplicated
// rather than shared because engine/materials should not depend on an
// RHI-Vulkan-backend-private header, and because it has a different
// capacity ceiling (kMaxMaterials, not kMaxTextures) - see plan.md's
// "Slot allocation and lifetime" section. Promoting
// BindlessSlotAllocator to a shared public aurore_rhi header instead is
// an allowed future mechanical cleanup, not required for M6.
class MaterialSlotAllocator {
public:
    [[nodiscard]] std::uint32_t allocate() {
        if (!free_slots_.empty()) {
            const std::uint32_t slot = free_slots_.back();
            free_slots_.pop_back();
            return slot;
        }
        return next_slot_++;
    }

    void free(std::uint32_t slot) {
        free_slots_.push_back(slot);
    }

    [[nodiscard]] std::uint32_t allocated_count() const noexcept {
        return next_slot_ - static_cast<std::uint32_t>(free_slots_.size());
    }

private:
    std::uint32_t next_slot_ = 0;
    std::vector<std::uint32_t> free_slots_;
};

} // namespace aurore::materials
