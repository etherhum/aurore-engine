#pragma once

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_io/scene.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "edit_history.hpp"

namespace aurore::editor {

struct SelectionIntent {
    std::uint64_t scene_epoch = 0;
    std::uint64_t revision = 0;
};

// Main owns one instance. Only values cross calls; no Scene/Registry/component
// observers or serialized state are retained. Image/frame admission belongs to
// the viewport; this authority guards scene, entity generation and intent order.
//
// The selected entities are an ordered set (ADR-0054 D5). The last one is the main one: the
// Inspector shows it and the handles stand on it. A range starts at the anchor: the entity last
// selected by itself, added or removed.
class SelectionState {
public:
    SelectionState() = default;
    ~SelectionState() = default;
    SelectionState(const SelectionState&) = delete;
    SelectionState& operator=(const SelectionState&) = delete;
    SelectionState(SelectionState&&) = delete;
    SelectionState& operator=(SelectionState&&) = delete;

    // The main entity. Destroyed/recycled entities leave the selection before any consumer observes
    // it; the one selected before them is then the main one.
    [[nodiscard]] ecs::Entity selected(const ecs::Registry& registry) noexcept;
    // All of them, the main one last. Valid until the selection changes.
    [[nodiscard]] std::span<const ecs::Entity> all(const ecs::Registry& registry) noexcept;
    [[nodiscard]] bool contains(ecs::Entity entity) const noexcept;

    // This one alone. Invalid handles are ignored; null is an explicit background/deselect intent.
    void select(const ecs::Registry& registry, ecs::Entity entity);
    // These, the last one as the main one. Invalid handles and repeated ones are left out.
    void select_all(const ecs::Registry& registry, std::vector<ecs::Entity> entities);
    // Adds the entity as the main one, or takes it out. An invalid handle is ignored.
    void toggle(const ecs::Registry& registry, ecs::Entity entity);
    // The rows from the anchor to `entity`, which becomes the main one, in place of the selection
    // or added to it. `rows` are the visible ones, in their order. With no anchor among them the
    // main entity takes its place, and without that either it is `entity` alone. The anchor stays.
    void select_range(const ecs::Registry& registry, std::span<const ecs::Entity> rows,
                      ecs::Entity entity, bool add);
    // For an action on one entity: the main one of the selection when it is in it, else alone.
    void focus(const ecs::Registry& registry, ecs::Entity entity);
    void clear() noexcept;

    // Call only at the successful committed Scene swap, never at load attempt.
    void scene_replaced() noexcept;
    [[nodiscard]] std::uint64_t scene_epoch() const noexcept;

    // An admitted synchronous query reserves an intent without changing selection.
    [[nodiscard]] SelectionIntent begin_intent() noexcept;

    // nullopt is unavailable; kNullEntity is genuine background. A valid result
    // consumes its intent so older/repeated results cannot overwrite newer state. With `toggle` the
    // entity is added or taken out, and the background changes nothing.
    [[nodiscard]] bool apply_result(const ecs::Registry& registry, SelectionIntent intent,
                                    std::optional<ecs::Entity> result, bool toggle = false);

private:
    void drop_destroyed(const ecs::Registry& registry) noexcept;

    std::vector<ecs::Entity> entities_; // no doubles, the main one last
    ecs::Entity anchor_ = ecs::kNullEntity;
    std::uint64_t scene_epoch_ = 1;
    std::uint64_t intent_revision_ = 0;
};

// Main keeps all three owners. CPU coverage uses this same load/prepare/commit path,
// not a copy of the caller. The callback is borrowed synchronously, without a
// std::function allocation; a load error is returned and a preparation exception propagates, and
// either leaves scene, selection and history untouched. A successful swap clears the history at the
// same commit point that advances the selection epoch: its entries name entities of the replaced
// Scene, and a numerically equal handle in the new one would be a different entity (ADR-0018
// section 3).
template <typename PrepareScene>
[[nodiscard]] std::expected<void, core::Error>
load_scene_preserving_selection(std::unique_ptr<scene_io::Scene>& current_scene,
                                SelectionState& selection, EditHistory& history,
                                const std::filesystem::path& path, PrepareScene&& prepare) {
    auto candidate = std::make_unique<scene_io::Scene>();
    if (auto loaded = candidate->load(path); !loaded) {
        return loaded;
    }
    std::forward<PrepareScene>(prepare)(*candidate);
    current_scene = std::move(candidate);
    selection.scene_replaced();
    history.clear();
    history.mark_saved();
    return {};
}

// File > New Scene (0041:T004): replaces the scene with an empty one at the same commit point a
// load uses (the selection epoch advances, the history is cleared).
inline void replace_with_empty_scene(std::unique_ptr<scene_io::Scene>& current_scene,
                                     SelectionState& selection, EditHistory& history) {
    current_scene = std::make_unique<scene_io::Scene>();
    selection.scene_replaced();
    history.clear();
    history.mark_saved();
}

} // namespace aurore::editor
