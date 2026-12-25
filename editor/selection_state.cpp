#include "selection_state.hpp"

#include <algorithm>
#include <cstddef>
#include <unordered_set>

namespace aurore::editor {

void SelectionState::drop_destroyed(const ecs::Registry& registry) noexcept {
    if (std::erase_if(entities_, [&](ecs::Entity entity) { return !registry.valid(entity); }) > 0) {
        ++intent_revision_;
    }
}

ecs::Entity SelectionState::selected(const ecs::Registry& registry) noexcept {
    drop_destroyed(registry);
    return entities_.empty() ? ecs::kNullEntity : entities_.back();
}

std::span<const ecs::Entity> SelectionState::all(const ecs::Registry& registry) noexcept {
    drop_destroyed(registry);
    return entities_;
}

bool SelectionState::contains(ecs::Entity entity) const noexcept {
    return std::ranges::find(entities_, entity) != entities_.end();
}

void SelectionState::select(const ecs::Registry& registry, ecs::Entity entity) {
    if (entity == ecs::kNullEntity) {
        clear();
        return;
    }
    if (!registry.valid(entity)) {
        return;
    }
    entities_.assign(1, entity);
    anchor_ = entity;
    ++intent_revision_;
}

void SelectionState::select_all(const ecs::Registry& registry, std::vector<ecs::Entity> entities) {
    // From the end, so that of a repeated entity the last place counts: the main one stays last.
    std::unordered_set<std::uint64_t> seen;
    std::ranges::reverse(entities);
    std::erase_if(entities, [&](ecs::Entity entity) {
        const std::uint64_t key =
            (static_cast<std::uint64_t>(entity.generation) << 32U) | entity.index;
        return !registry.valid(entity) || !seen.insert(key).second;
    });
    std::ranges::reverse(entities);
    entities_ = std::move(entities);
    anchor_ = entities_.empty() ? ecs::kNullEntity : entities_.back();
    ++intent_revision_;
}

void SelectionState::toggle(const ecs::Registry& registry, ecs::Entity entity) {
    drop_destroyed(registry);
    if (!registry.valid(entity)) {
        return;
    }
    if (std::erase(entities_, entity) == 0) {
        entities_.push_back(entity);
    }
    anchor_ = entity;
    ++intent_revision_;
}

void SelectionState::select_range(const ecs::Registry& registry, std::span<const ecs::Entity> rows,
                                  ecs::Entity entity, bool add) {
    const auto to = std::ranges::find(rows, entity);
    if (to == rows.end() || !registry.valid(entity)) {
        return;
    }
    auto from = std::ranges::find(rows, anchor_);
    if (from == rows.end()) {
        from = std::ranges::find(rows, selected(registry));
    }
    if (from == rows.end()) {
        from = to;
    }
    const ecs::Entity anchor = *from;
    std::vector<ecs::Entity> range = from <= to ? std::vector<ecs::Entity>(from, to + 1)
                                                : std::vector<ecs::Entity>(to, from + 1);
    if (from > to) {
        std::ranges::reverse(range);
    }
    if (add) {
        range.insert(range.begin(), entities_.begin(), entities_.end());
    }
    select_all(registry, std::move(range));
    anchor_ = anchor;
}

void SelectionState::focus(const ecs::Registry& registry, ecs::Entity entity) {
    const auto found = std::ranges::find(entities_, entity);
    if (found == entities_.end() || !registry.valid(entity)) {
        select(registry, entity);
        return;
    }
    std::rotate(found, found + 1, entities_.end());
    anchor_ = entity;
    ++intent_revision_;
}

void SelectionState::clear() noexcept {
    entities_.clear();
    anchor_ = ecs::kNullEntity;
    ++intent_revision_;
}

void SelectionState::scene_replaced() noexcept {
    ++scene_epoch_;
    clear();
}

std::uint64_t SelectionState::scene_epoch() const noexcept {
    return scene_epoch_;
}

SelectionIntent SelectionState::begin_intent() noexcept {
    ++intent_revision_;
    return {.scene_epoch = scene_epoch_, .revision = intent_revision_};
}

bool SelectionState::apply_result(const ecs::Registry& registry, SelectionIntent intent,
                                  std::optional<ecs::Entity> result, bool toggle) {
    if (intent.scene_epoch != scene_epoch_ || intent.revision != intent_revision_ || !result ||
        (*result != ecs::kNullEntity && !registry.valid(*result))) {
        return false;
    }
    if (!toggle) {
        select(registry, *result);
    } else if (*result != ecs::kNullEntity) {
        this->toggle(registry, *result);
    } else {
        ++intent_revision_;
    }
    return true;
}

} // namespace aurore::editor
