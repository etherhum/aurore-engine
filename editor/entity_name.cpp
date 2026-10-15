#include "entity_name.hpp"

#include <aurore/ecs/name.hpp>

#include <algorithm>
#include <optional>
#include <utility>

#include "edit_history.hpp"

namespace aurore::editor {

std::string unnamed_entity_label(ecs::Entity entity) {
    return "Entity " + std::to_string(entity.index);
}

std::string entity_label(const ecs::Registry& registry, ecs::Entity entity) {
    if (registry.valid(entity) && registry.has<ecs::Name>(entity)) {
        const std::string& name = registry.get<ecs::Name>(entity).value;
        if (!name.empty()) {
            return name;
        }
    }
    return unnamed_entity_label(entity);
}

bool set_entity_name(ecs::Registry& registry, ecs::Entity entity, std::string_view raw) {
    if (!registry.valid(entity)) {
        return false;
    }

    std::string normalized = ecs::normalize_name(raw);
    const bool had_name = registry.has<ecs::Name>(entity);
    if (normalized.empty()) {
        if (!had_name) {
            return false;
        }
        registry.remove<ecs::Name>(entity);
        return true;
    }

    if (had_name) {
        std::string& stored = registry.get<ecs::Name>(entity).value;
        if (stored == normalized) {
            return false;
        }
        stored = std::move(normalized);
        return true;
    }
    registry.emplace<ecs::Name>(entity, ecs::Name{.value = std::move(normalized)});
    return true;
}

void NameEditSession::commit(ecs::Registry& registry, EditHistory& history) {
    // The one place a user name edit is applied and recorded: the before text is read first,
    // and only a commit that really changed the stored name becomes an undo entry.
    const auto stored = [&registry](ecs::Entity entity) -> std::optional<std::string> {
        if (registry.valid(entity) && registry.has<ecs::Name>(entity) &&
            !registry.get<ecs::Name>(entity).value.empty()) {
            return registry.get<ecs::Name>(entity).value;
        }
        return std::nullopt;
    };
    std::optional<std::string> before = stored(entity_);
    if (set_entity_name(registry, entity_, buffer_.data())) {
        history.record_name(entity_, std::move(before), stored(entity_));
    }
}

void NameEditSession::reconcile(ecs::Registry& registry, EditHistory& history, ecs::Entity selected,
                                std::uint64_t scene_epoch) {
    if (!editing_) {
        return;
    }
    if (scene_epoch != scene_epoch_) {
        editing_ = false; // The edit's Scene is gone: discard, never retarget.
        return;
    }
    if (entity_ != selected || !registry.valid(selected)) {
        commit(registry, history);
        editing_ = false;
    }
}

void NameEditSession::sync_idle_buffer(const ecs::Registry& registry, ecs::Entity selected,
                                       std::uint64_t scene_epoch) {
    if (editing_) {
        return;
    }
    entity_ = selected;
    scene_epoch_ = scene_epoch;
    buffer_.fill('\0');
    if (registry.valid(selected) && registry.has<ecs::Name>(selected)) {
        const std::string& name = registry.get<ecs::Name>(selected).value;
        // normalize_name guarantees <= kMaxNameBytes; the clamp protects the buffer from
        // a writer that bypassed it, keeping the final byte a terminator.
        const std::size_t length = std::min(name.size(), buffer_.size() - 1);
        std::copy_n(name.data(), length, buffer_.data());
    }
}

void NameEditSession::mark_editing() noexcept {
    editing_ = true;
}

void NameEditSession::settle(ecs::Registry& registry, EditHistory& history, bool field_active) {
    if (editing_ && !field_active) {
        commit(registry, history);
        editing_ = false;
    }
}

char* NameEditSession::buffer() noexcept {
    return buffer_.data();
}

std::size_t NameEditSession::capacity() const noexcept {
    return buffer_.size();
}

bool NameEditSession::editing() const noexcept {
    return editing_;
}

} // namespace aurore::editor
