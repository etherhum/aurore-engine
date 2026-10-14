#include "selection_state.hpp"

namespace aurore::editor {

ecs::Entity SelectionState::selected(const ecs::Registry& registry) noexcept {
    if (selected_ != ecs::kNullEntity && !registry.valid(selected_)) {
        clear();
    }
    return selected_;
}

void SelectionState::select(const ecs::Registry& registry, ecs::Entity entity) noexcept {
    if (entity != ecs::kNullEntity && !registry.valid(entity)) {
        return;
    }
    selected_ = entity;
    ++intent_revision_;
}

void SelectionState::clear() noexcept {
    selected_ = ecs::kNullEntity;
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
                                  std::optional<ecs::Entity> result) noexcept {
    if (intent.scene_epoch != scene_epoch_ || intent.revision != intent_revision_ || !result ||
        (*result != ecs::kNullEntity && !registry.valid(*result))) {
        return false;
    }
    selected_ = *result;
    ++intent_revision_;
    return true;
}

} // namespace aurore::editor
