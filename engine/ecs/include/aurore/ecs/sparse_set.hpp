#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace aurore::ecs {

// SparseSet<T> - a paged sparse-set component pool (M10, spec 0010 R2/R3).
//
// Standard paged-sparse-set shape (see plan.md's "Data layout" and
// research.md Question 1's cited sources): a sparse array mapping an
// entity index -> a position in a packed dense array, plus two aligned
// dense arrays (entity indices and components). Paging the sparse array
// (fixed-size pages allocated lazily) avoids allocating an array sized to
// the largest entity index ever created - a single very-high-index entity
// only forces allocation of the one page it falls in, not the whole
// range up to it.
//
// `emplace`/`erase`/`contains`/`get` are all O(1) (erase via swap-and-pop
// against the dense arrays, updating the sparse entry of the element that
// gets swapped into the erased slot).
template <typename T> class SparseSet {
public:
    static constexpr std::size_t kPageSize = 4096;

    [[nodiscard]] bool contains(std::uint32_t entity_index) const noexcept {
        const std::size_t page = entity_index / kPageSize;
        if (page >= sparse_pages_.size() || sparse_pages_[page].empty()) {
            return false;
        }
        const std::uint32_t pos = sparse_pages_[page][entity_index % kPageSize];
        return pos != kInvalidPos && pos < dense_entities_.size() &&
               dense_entities_[pos] == entity_index;
    }

    // Inserts (or overwrites, if already present) the component for
    // `entity_index`. Returns a reference to the stored component.
    template <typename... Args> T& emplace(std::uint32_t entity_index, Args&&... args) {
        if (contains(entity_index)) {
            T& slot = dense_components_[sparse_at(entity_index)];
            slot = T(std::forward<Args>(args)...);
            return slot;
        }

        ensure_page(entity_index);
        const std::uint32_t new_pos = static_cast<std::uint32_t>(dense_entities_.size());
        dense_entities_.push_back(entity_index);
        dense_components_.emplace_back(std::forward<Args>(args)...);
        sparse_pages_[entity_index / kPageSize][entity_index % kPageSize] = new_pos;
        return dense_components_.back();
    }

    // Removes the component for `entity_index`, if present. No-op
    // (asserts in debug) otherwise. Swap-and-pop: the last dense element
    // is moved into the erased slot and its sparse entry is updated -
    // every other entity's dense position is left untouched.
    void erase(std::uint32_t entity_index) {
        if (!contains(entity_index)) {
            return;
        }

        const std::uint32_t erased_pos = sparse_at(entity_index);
        const std::uint32_t last_pos = static_cast<std::uint32_t>(dense_entities_.size() - 1);

        if (erased_pos != last_pos) {
            dense_entities_[erased_pos] = dense_entities_[last_pos];
            dense_components_[erased_pos] = std::move(dense_components_[last_pos]);
            const std::uint32_t moved_entity = dense_entities_[erased_pos];
            sparse_pages_[moved_entity / kPageSize][moved_entity % kPageSize] = erased_pos;
        }

        dense_entities_.pop_back();
        dense_components_.pop_back();
        sparse_pages_[entity_index / kPageSize][entity_index % kPageSize] = kInvalidPos;
    }

    [[nodiscard]] T& get(std::uint32_t entity_index) {
        assert(contains(entity_index) &&
               "SparseSet::get on an entity index without this component");
        return dense_components_[sparse_at(entity_index)];
    }

    [[nodiscard]] const T& get(std::uint32_t entity_index) const {
        assert(contains(entity_index) &&
               "SparseSet::get on an entity index without this component");
        return dense_components_[sparse_at(entity_index)];
    }

    [[nodiscard]] std::size_t size() const noexcept {
        return dense_entities_.size();
    }
    [[nodiscard]] bool empty() const noexcept {
        return dense_entities_.empty();
    }

    // Dense-array access, aligned by index: entities()[i] owns
    // components()[i]. Used by View<Ts...> to drive iteration from the
    // smallest pool.
    [[nodiscard]] const std::vector<std::uint32_t>& entities() const noexcept {
        return dense_entities_;
    }
    [[nodiscard]] std::vector<T>& components() noexcept {
        return dense_components_;
    }
    [[nodiscard]] const std::vector<T>& components() const noexcept {
        return dense_components_;
    }

private:
    static constexpr std::uint32_t kInvalidPos = 0xFFFFFFFFu;

    void ensure_page(std::uint32_t entity_index) {
        const std::size_t page = entity_index / kPageSize;
        if (page >= sparse_pages_.size()) {
            sparse_pages_.resize(page + 1);
        }
        if (sparse_pages_[page].empty()) {
            sparse_pages_[page].assign(kPageSize, kInvalidPos);
        }
    }

    [[nodiscard]] std::uint32_t sparse_at(std::uint32_t entity_index) const noexcept {
        return sparse_pages_[entity_index / kPageSize][entity_index % kPageSize];
    }

    std::vector<std::vector<std::uint32_t>> sparse_pages_; // entity index -> dense position, paged
    std::vector<std::uint32_t> dense_entities_;            // dense position -> entity index
    std::vector<T> dense_components_;                      // dense position -> component
};

} // namespace aurore::ecs
