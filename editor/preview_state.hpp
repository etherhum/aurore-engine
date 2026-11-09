#pragma once

#include <aurore/assets/asset_id.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "thumbnail_cache.hpp"

namespace aurore::editor {

// The device- and ImGui-free policy of the asset previews (0023:T006, extracted from AssetPreview
// so it runs under CPU tests): the thumbnail cache with the preview pane, which preview renders
// next, what a catalog change or a material edit invalidates, when a render may start and when a
// retired ImGui descriptor set may be released. AssetPreview owns one and does only the GPU and
// ImGui work around it.

// The larger preview of the selected asset.
struct PreviewPane {
    std::optional<PreviewKey> key;
    ThumbnailState state = ThumbnailState::Pending;
};

// The preview the next frame renders (at most one per frame).
struct NextPreview {
    PreviewKey key;
    bool is_pane = false;
    // The thumbnail slot; unused for the pane.
    std::uint32_t slot = 0;
};

class PreviewState {
public:
    // A retired descriptor set is released only after this many submitted frames, the frames in
    // flight that may still sample it.
    static constexpr std::uint64_t kRemovalDelayFrames = 2;

    explicit PreviewState(std::size_t capacity = ThumbnailCache::kDefaultCapacity)
        : cache_(capacity) {}

    [[nodiscard]] ThumbnailCache& cache() noexcept {
        return cache_;
    }
    [[nodiscard]] const ThumbnailCache& cache() const noexcept {
        return cache_;
    }
    [[nodiscard]] const PreviewPane& pane() const noexcept {
        return pane_;
    }

    // Starts a frame (ends the visibility of every key). A changed catalog revision drops the
    // previews, and the pane, of assets `keep` rejects and puts every failed preview back to
    // pending (a rescan is also the user's way to say a file was fixed); each of
    // `updated_materials` (edited since the last frame) goes back to pending, pane included.
    void begin_frame(std::uint64_t catalog_revision,
                     const std::function<bool(assets::AssetId)>& keep,
                     std::span<const assets::AssetId> updated_materials);

    // The pane shows `key` (nullopt: nothing). A changed key starts pending, the same key keeps
    // its state.
    void select_pane(const std::optional<PreviewKey>& key);

    // The preview to render this frame: nothing after a frame that was not submitted (a load
    // would have no frame to draw it and the device frees no slot while it skips frames),
    // otherwise the pane while it is pending, else the oldest pending visible thumbnail.
    [[nodiscard]] std::optional<NextPreview> next_preview() const;

    // The preview was rendered by a submitted frame: pending -> ready.
    void complete(const NextPreview& preview);
    // Its load or drawing failed: pending -> failed (retried only after a catalog change or an
    // edit of the asset).
    void fail(const NextPreview& preview);

    // Called once per frame with Device::render_frame's result.
    void finish_frame(bool submitted) noexcept {
        last_frame_submitted_ = submitted;
        if (submitted) {
            ++submitted_frames_;
        }
    }
    [[nodiscard]] std::uint64_t submitted_frames() const noexcept {
        return submitted_frames_;
    }

    // Drops every preview and the pane; retired descriptor sets stay queued.
    void clear();

    // Queues a descriptor set (as an opaque handle) for release.
    void retire(std::uintptr_t handle);
    // The retired handles that may be released now (all of them with `everything`), removed from
    // the queue.
    [[nodiscard]] std::vector<std::uintptr_t> take_releasable(bool everything);
    [[nodiscard]] std::size_t retired_count() const noexcept {
        return retired_.size();
    }

private:
    struct Retired {
        std::uintptr_t handle = 0;
        std::uint64_t submitted_at = 0;
    };

    ThumbnailCache cache_;
    PreviewPane pane_;
    std::uint64_t catalog_revision_ = 0;
    // Whether the last render_frame submitted.
    bool last_frame_submitted_ = true;
    std::uint64_t submitted_frames_ = 0;
    std::vector<Retired> retired_;
};

} // namespace aurore::editor
