#pragma once

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/registry.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace aurore::editor {

class EditHistory;

// The fallback text for an entity without a Name ("Entity <index>").
[[nodiscard]] std::string unnamed_entity_label(ecs::Entity entity);

// The single display-text source for an entity (Hierarchy row, drag tooltip):
// its Name, or "Entity <index>" when unnamed. Display only - names are never
// identity and may repeat. Returns by value so no reference into component storage
// escapes.
[[nodiscard]] std::string entity_label(const ecs::Registry& registry, ecs::Entity entity);

// The single mutation path for names (ADR-0018 section 1): applies
// ecs::normalize_name; an empty result removes the Name component (unnamed).
// An invalid entity is ignored. Returns true when the stored name changed.
bool set_entity_name(ecs::Registry& registry, ecs::Entity entity, std::string_view raw);

// The Inspector name field's pending text, as plain testable state (no ImGui). ImGui
// edits a caller-owned buffer across frames, so the typed text lives here together
// with the entity and scene epoch it was loaded for - values only, no Scene/Registry
// observer. One edit is committed exactly once through set_entity_name, and a commit that
// changes the name is recorded in the edit history (before and after text) as one entry:
//   - when the field is no longer active (Enter, focus loss, Escape-revert, or the
//     field was not submitted while editing);
//   - when the selection moved on, to the entity it was typed for, never the new one;
//   - never after the scene was replaced: the edit's entity belongs to the old Scene,
//     and a numerically equal handle in the new one is a different entity.
class NameEditSession {
public:
    // Frame start, before the field is drawn: resolves an edit left open by a
    // selection change (commit to its entity) or a scene replacement (discard).
    void reconcile(ecs::Registry& registry, EditHistory& history, ecs::Entity selected,
                   std::uint64_t scene_epoch);

    // While no edit is open, loads the entity's current name into the buffer.
    void sync_idle_buffer(const ecs::Registry& registry, ecs::Entity selected,
                          std::uint64_t scene_epoch);

    // The field just became active.
    void mark_editing() noexcept;

    // After the field is drawn: commits an open edit once the field is not active.
    void settle(ecs::Registry& registry, EditHistory& history, bool field_active);

    [[nodiscard]] char* buffer() noexcept;
    [[nodiscard]] std::size_t capacity() const noexcept;
    [[nodiscard]] bool editing() const noexcept;

private:
    void commit(ecs::Registry& registry, EditHistory& history);

    ecs::Entity entity_ = ecs::kNullEntity;
    std::uint64_t scene_epoch_ = 0;
    std::array<char, ecs::kMaxNameBytes + 1> buffer_{};
    bool editing_ = false;
};

} // namespace aurore::editor
