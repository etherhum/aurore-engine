#pragma once

#include <array>
#include <cstddef>
#include <tuple>
#include <utility>
#include <vector>

#include "aurore/ecs/entity.hpp"
#include "aurore/ecs/registry.hpp"

namespace aurore::ecs {

// View<Ts...>: a query over entities that have all of Ts... (M10, spec
// 0010 R4). No archetype-style "groups" optimization in this first cut
// (research.md Question 1) - on construction, picks whichever requested
// component pool currently has the fewest entries to drive iteration,
// testing membership in the remaining pools for each candidate entity.
//
// begin()/end() yield component references (read-only for EntityGuid). The view holds
// a snapshot list of matching entity indices computed at construction
// time - mutating the registry's component pools while iterating an
// existing View is not supported (mirrors this project's general
// "iterate, don't mutate the same collection during iteration" convention;
// not otherwise enforced/asserted in this first cut).
template <typename... Ts> class View {
public:
    explicit View(Registry& registry) : registry_(&registry) {
        // Pick the smallest pool among Ts... to drive iteration.
        const std::array<std::size_t, sizeof...(Ts)> sizes{registry.pool_for<Ts>().size()...};
        std::size_t smallest_size = sizes[0];
        std::size_t smallest_pool_idx = 0;
        for (std::size_t i = 1; i < sizes.size(); ++i) {
            if (sizes[i] < smallest_size) {
                smallest_size = sizes[i];
                smallest_pool_idx = i;
            }
        }

        collect_candidates(smallest_pool_idx, std::index_sequence_for<Ts...>{});
    }

    class Iterator {
    public:
        Iterator(Registry* registry, const std::vector<std::uint32_t>* entities, std::size_t pos)
            : registry_(registry), entities_(entities), pos_(pos) {}

        [[nodiscard]] bool operator!=(const Iterator& other) const noexcept {
            return pos_ != other.pos_;
        }
        [[nodiscard]] bool operator==(const Iterator& other) const noexcept {
            return pos_ == other.pos_;
        }

        Iterator& operator++() noexcept {
            ++pos_;
            return *this;
        }

        [[nodiscard]] std::tuple<Entity, Registry::Component<Ts>&...> operator*() const {
            const std::uint32_t index = (*entities_)[pos_];
            const Entity entity{.index = index, .generation = generation_of(index)};
            return {entity, registry_->pool_for<Ts>().get(index)...};
        }

    private:
        [[nodiscard]] std::uint32_t generation_of(std::uint32_t index) const noexcept {
            // The View only ever holds indices for entities currently
            // alive and holding all Ts..., so reconstruct the Entity by
            // asking Registry::valid-adjacent state; Registry does not
            // expose per-index generation directly, so we search via
            // create()-independent lookup: Registry stores generation in
            // its own entity table, exposed narrowly via this helper.
            return registry_->generation_of(index);
        }

        Registry* registry_;
        const std::vector<std::uint32_t>* entities_;
        std::size_t pos_;
    };

    [[nodiscard]] Iterator begin() const {
        return Iterator(registry_, &candidates_, 0);
    }
    [[nodiscard]] Iterator end() const {
        return Iterator(registry_, &candidates_, candidates_.size());
    }

private:
    template <std::size_t... Is>
    void collect_candidates(std::size_t smallest_pool_idx, std::index_sequence<Is...>) {
        // Dispatch at runtime to the compile-time-known smallest pool by
        // trying each index in turn (sizeof...(Ts) is always small).
        (try_collect_from<Is>(smallest_pool_idx), ...);
    }

    template <std::size_t I> void try_collect_from(std::size_t smallest_pool_idx) {
        if (I != smallest_pool_idx) {
            return;
        }
        using DriverType = std::tuple_element_t<I, std::tuple<Ts...>>;
        for (std::uint32_t index : registry_->pool_for<DriverType>().entities()) {
            if ((registry_->pool_for<Ts>().contains(index) && ...)) {
                candidates_.push_back(index);
            }
        }
    }

    Registry* registry_;
    std::vector<std::uint32_t> candidates_;
};

} // namespace aurore::ecs
