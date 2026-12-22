#include "thumbnail_cache.hpp"

#include <algorithm>
#include <vector>

namespace aurore::editor {

std::size_t PreviewKeyHash::operator()(const PreviewKey& key) const noexcept {
    const std::size_t id_hash = std::hash<core::AssetId>{}(key.id);
    const auto kind = static_cast<std::size_t>(key.kind);
    return id_hash ^ ((kind + 0x9e3779b97f4a7c15ULL) + (id_hash << 6) + (id_hash >> 2));
}

ThumbnailCache::ThumbnailCache(std::size_t capacity)
    : capacity_(capacity == 0 ? 1 : capacity), slot_used_(capacity_, false) {}

std::size_t ThumbnailCache::capacity() const noexcept {
    return capacity_;
}

std::size_t ThumbnailCache::size() const noexcept {
    return entries_.size();
}

void ThumbnailCache::begin_frame() {
    ++frame_;
}

void ThumbnailCache::repend(const std::function<bool(const PreviewKey&, const Entry&)>& which) {
    std::vector<Entry*> entries;
    for (auto& [key, entry] : entries_) {
        if (entry.state != ThumbnailState::Pending && which(key, entry)) {
            entries.push_back(&entry);
        }
    }
    // Not in the order of the map, which each standard library chooses.
    std::ranges::sort(entries, {}, &Entry::queue_order);
    for (Entry* entry : entries) {
        entry->state = ThumbnailState::Pending;
        entry->queue_order = ++clock_;
    }
}

ThumbnailLookup ThumbnailCache::touch(const PreviewKey& key) {
    if (const auto it = entries_.find(key); it != entries_.end()) {
        it->second.recency = ++clock_;
        it->second.visible_frame = frame_;
        return {.state = it->second.state, .slot = it->second.slot};
    }

    std::optional<std::uint32_t> slot;
    for (std::size_t i = 0; i < slot_used_.size(); ++i) {
        if (!slot_used_[i]) {
            slot = static_cast<std::uint32_t>(i);
            break;
        }
    }
    if (!slot) {
        auto victim = entries_.end();
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            if (it->second.visible_frame == frame_) {
                continue;
            }
            if (victim == entries_.end() || it->second.recency < victim->second.recency) {
                victim = it;
            }
        }
        if (victim == entries_.end()) {
            return {.state = ThumbnailState::Pending, .slot = std::nullopt};
        }
        slot = victim->second.slot;
        entries_.erase(victim);
    }

    slot_used_[*slot] = true;
    const Entry entry{.state = ThumbnailState::Pending,
                      .slot = *slot,
                      .recency = ++clock_,
                      .queue_order = ++clock_,
                      .visible_frame = frame_};
    entries_.emplace(key, entry);
    return {.state = ThumbnailState::Pending, .slot = *slot};
}

std::optional<PreviewRequest> ThumbnailCache::next_request() const {
    const std::pair<const PreviewKey, Entry>* best = nullptr;
    for (const auto& item : entries_) {
        const Entry& e = item.second;
        if (e.state != ThumbnailState::Pending || e.visible_frame != frame_) {
            continue;
        }
        if (best == nullptr || e.queue_order < best->second.queue_order) {
            best = &item;
        }
    }
    if (best == nullptr) {
        return std::nullopt;
    }
    return PreviewRequest{.key = best->first, .slot = best->second.slot};
}

void ThumbnailCache::complete(const PreviewKey& key) {
    if (const auto it = entries_.find(key);
        it != entries_.end() && it->second.state == ThumbnailState::Pending) {
        it->second.state = ThumbnailState::Ready;
    }
}

void ThumbnailCache::fail(const PreviewKey& key) {
    if (const auto it = entries_.find(key);
        it != entries_.end() && it->second.state == ThumbnailState::Pending) {
        it->second.state = ThumbnailState::Failed;
    }
}

void ThumbnailCache::invalidate(core::AssetId id) {
    repend([id](const PreviewKey& key, const Entry&) { return key.id == id; });
}

void ThumbnailCache::invalidate_all() {
    repend([](const PreviewKey&, const Entry&) { return true; });
}

void ThumbnailCache::retry_failed() {
    repend([](const PreviewKey&, const Entry& entry) {
        return entry.state == ThumbnailState::Failed;
    });
}

void ThumbnailCache::retain(const std::function<bool(core::AssetId)>& keep) {
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (keep(it->first.id)) {
            ++it;
        } else {
            slot_used_[it->second.slot] = false;
            it = entries_.erase(it);
        }
    }
}

void ThumbnailCache::clear() {
    entries_.clear();
    slot_used_.assign(capacity_, false);
}

} // namespace aurore::editor
