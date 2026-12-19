#pragma once

#include <aurore/materials/material_params.hpp>
#include <aurore/materials/material_table.hpp>

#include <cstdint>
#include <utility>

namespace aurore::materials {

// One material: owns a slot of a MaterialTable, which must outlive it, and returns the slot when it
// is destroyed. Move-only, since a copy would own the same slot twice. Not thread-safe.
class MaterialInstance {
public:
    // Throws std::runtime_error when the table is full.
    MaterialInstance(MaterialTable& table, const MaterialParams& params)
        : table_(&table), material_index_(table.add(params)) {}

    ~MaterialInstance() {
        release();
    }

    MaterialInstance(const MaterialInstance&) = delete;
    MaterialInstance& operator=(const MaterialInstance&) = delete;

    MaterialInstance(MaterialInstance&& other) noexcept
        : table_(std::exchange(other.table_, nullptr)), material_index_(other.material_index_) {}

    MaterialInstance& operator=(MaterialInstance&& other) noexcept {
        if (this != &other) {
            release();
            table_ = std::exchange(other.table_, nullptr);
            material_index_ = other.material_index_;
        }
        return *this;
    }

    // Replaces this material's record in its slot.
    void set_params(const MaterialParams& params) {
        table_->update(material_index_, params);
    }

    [[nodiscard]] const MaterialParams& params() const noexcept {
        return table_->records()[material_index_];
    }
    // The slot, which a draw names (scene_renderer::Draw::material_index).
    [[nodiscard]] std::uint32_t material_index() const noexcept {
        return material_index_;
    }

private:
    void release() noexcept {
        if (table_ != nullptr) {
            table_->remove(material_index_);
        }
    }

    MaterialTable* table_ = nullptr;
    std::uint32_t material_index_ = 0;
};

} // namespace aurore::materials
