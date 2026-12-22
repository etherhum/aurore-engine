#pragma once

#include <aurore/assets/asset_metadata.hpp>
#include <aurore/core/asset_id.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <unordered_map>
#include <vector>

namespace aurore::editor {

// The bookkeeping of the asset thumbnail cache (0023:T003, ADR-0022 section 4). It has no ImGui
// or device dependency, so it is CPU-tested. A slot index is the stable identity of a pooled GPU
// image owned elsewhere; this class only decides which key owns which slot and what must be
// rendered next (the owner renders at most one request per frame).

struct PreviewKey {
    core::AssetId id;
    assets::AssetKind kind = assets::AssetKind::Mesh;

    friend bool operator==(const PreviewKey&, const PreviewKey&) noexcept = default;
};

// Hashes both the id and the kind.
struct PreviewKeyHash {
    [[nodiscard]] std::size_t operator()(const PreviewKey& key) const noexcept;
};

enum class ThumbnailState : std::uint8_t { Pending, Ready, Failed };

struct ThumbnailLookup {
    ThumbnailState state = ThumbnailState::Pending;
    // Nullopt: nothing is available for this key, draw the placeholder.
    std::optional<std::uint32_t> slot;
};

struct PreviewRequest {
    PreviewKey key;
    std::uint32_t slot = 0;
};

class ThumbnailCache {
public:
    static constexpr std::size_t kDefaultCapacity = 256;

    // `capacity` thumbnail slots; 0 is treated as 1.
    explicit ThumbnailCache(std::size_t capacity = kDefaultCapacity);

    // The number of slots; slot indices are always in [0, capacity()).
    [[nodiscard]] std::size_t capacity() const noexcept;
    // The number of entries held (each owns one slot).
    [[nodiscard]] std::size_t size() const noexcept;

    // Ends the visibility of every key (call once per frame, before the touches).
    void begin_frame();

    // Marks `key` visible this frame and makes it the most recently used. A present key reports
    // its own state and slot. An absent key takes the lowest free slot, else evicts the least
    // recently used entry not visible this frame and reuses its slot; it is Pending and queued.
    // When every slot is held by an entry visible this frame, nothing is created and
    // {Pending, nullopt} is returned.
    ThumbnailLookup touch(const PreviewKey& key);

    // The oldest Pending entry visible this frame (queue order: creation or last re-set to
    // Pending), or nullopt. Does not consume: the same request is returned until complete, fail,
    // invalidate or eviction changes it. Failed entries are never returned.
    [[nodiscard]] std::optional<PreviewRequest> next_request() const;

    // Pending -> Ready. No-op for an unknown key or a non-pending one.
    void complete(const PreviewKey& key);
    // Pending -> Failed (retried only after an invalidate). Same no-ops as complete.
    void fail(const PreviewKey& key);

    // Every entry of `id` (any kind) goes back to Pending, keeping its slot; entries that were
    // not Pending are re-queued at the back.
    void invalidate(core::AssetId id);
    // As invalidate, for every entry.
    void invalidate_all();
    // Every Failed entry goes back to Pending (re-queued at the back); Ready and Pending entries
    // are untouched. A rescan uses it so an asset fixed on disk is previewed again.
    void retry_failed();

    // Drops the entries whose id `keep` rejects; their slots become free.
    void retain(const std::function<bool(core::AssetId)>& keep);
    // Drops every entry.
    void clear();

private:
    struct Entry {
        ThumbnailState state = ThumbnailState::Pending;
        std::uint32_t slot = 0;
        std::uint64_t recency = 0;     // larger = more recently touched
        std::uint64_t queue_order = 0; // larger = queued later
        std::uint64_t visible_frame = 0;
    };

    // Queues the matching entries again, behind the pending ones and in their previous order.
    void repend(const std::function<bool(const PreviewKey&, const Entry&)>& which);

    std::size_t capacity_;
    std::unordered_map<PreviewKey, Entry, PreviewKeyHash> entries_;
    std::vector<bool> slot_used_;
    std::uint64_t clock_ = 0;
    std::uint64_t frame_ = 1; // entries start at visible_frame 0, so they are not visible
};

} // namespace aurore::editor
