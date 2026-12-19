#pragma once

#include <aurore/materials/material_params.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace aurore::materials {

// The material records that draws select by index (ADR-0043 Decision 5). CPU data only: each frame
// a renderer copies records() into memory of that frame (scene_renderer::FrameInput::materials), so
// a record or a slot may change at any time without reaching a frame already recorded. Not
// thread-safe. Its address must stay the same while a MaterialInstance uses it.
class MaterialTable {
public:
    // What the shaders' table holds.
    static constexpr std::uint32_t kCapacity = gpu_layouts::kMaxMaterials;

    MaterialTable() {
        free_slots_.reserve(kCapacity); // so that remove() never allocates
    }
    ~MaterialTable() = default;
    MaterialTable(const MaterialTable&) = delete;
    MaterialTable& operator=(const MaterialTable&) = delete;
    MaterialTable(MaterialTable&&) = delete;
    MaterialTable& operator=(MaterialTable&&) = delete;

    // Stores `params` in a free slot, the last one freed first, and returns its index. Throws
    // std::runtime_error when every slot is in use.
    [[nodiscard]] std::uint32_t add(const MaterialParams& params) {
        if (!free_slots_.empty()) {
            const std::uint32_t slot = free_slots_.back();
            free_slots_.pop_back();
            records_[slot] = params;
            return slot;
        }
        if (records_.size() >= kCapacity) {
            throw std::runtime_error("every slot of the material table is in use");
        }
        records_.push_back(params);
        return static_cast<std::uint32_t>(records_.size() - 1);
    }

    // Replaces the record of a slot that is in use.
    void update(std::uint32_t slot, const MaterialParams& params) {
        records_.at(slot) = params;
    }

    // Frees a slot that is in use; its record stays until the slot is taken again.
    void remove(std::uint32_t slot) noexcept {
        free_slots_.push_back(slot);
    }

    // Every record by slot, up to the highest slot ever used.
    [[nodiscard]] std::span<const MaterialParams> records() const noexcept {
        return records_;
    }
    // The slots in use, and the ones add() can still hand out.
    [[nodiscard]] std::uint32_t size() const noexcept {
        return static_cast<std::uint32_t>(records_.size() - free_slots_.size());
    }
    [[nodiscard]] std::uint32_t free_count() const noexcept {
        return kCapacity - size();
    }

private:
    std::vector<MaterialParams> records_;
    std::vector<std::uint32_t> free_slots_;
};

} // namespace aurore::materials
