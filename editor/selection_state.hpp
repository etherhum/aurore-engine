#pragma once

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_io/scene.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <utility>

#include "edit_history.hpp"

namespace aurore::editor {

struct SelectionIntent {
    std::uint64_t scene_epoch = 0;
    std::uint64_t revision = 0;
};

// Main owns one instance. Only values cross calls; no Scene/Registry/component
// observers or serialized state are retained. Image/frame admission belongs to
// the viewport; this authority guards scene, entity generation and intent order.
class SelectionState {
public:
    SelectionState() = default;
    ~SelectionState() = default;
    SelectionState(const SelectionState&) = delete;
    SelectionState& operator=(const SelectionState&) = delete;
    SelectionState(SelectionState&&) = delete;
    SelectionState& operator=(SelectionState&&) = delete;

    // Clears a destroyed/recycled selection before any consumer observes it.
    [[nodiscard]] ecs::Entity selected(const ecs::Registry& registry) noexcept;

    // Invalid handles are ignored; null is an explicit background/deselect intent.
    void select(const ecs::Registry& registry, ecs::Entity entity) noexcept;
    void clear() noexcept;

    // Call only at the successful committed Scene swap, never at load attempt.
    void scene_replaced() noexcept;
    [[nodiscard]] std::uint64_t scene_epoch() const noexcept;

    // An admitted synchronous query reserves an intent without changing selection.
    [[nodiscard]] SelectionIntent begin_intent() noexcept;

    // nullopt is unavailable; kNullEntity is genuine background. A valid result
    // consumes its intent so older/repeated results cannot overwrite newer state.
    [[nodiscard]] bool apply_result(const ecs::Registry& registry, SelectionIntent intent,
                                    std::optional<ecs::Entity> result) noexcept;

private:
    ecs::Entity selected_ = ecs::kNullEntity;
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
