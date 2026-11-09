#include "preview_state.hpp"

namespace aurore::editor {

void PreviewState::begin_frame(std::uint64_t catalog_revision,
                               const std::function<bool(assets::AssetId)>& keep,
                               std::span<const assets::AssetId> updated_materials) {
    cache_.begin_frame();

    // Assets that left the catalog (a rescan) lose their previews.
    if (catalog_revision != catalog_revision_) {
        catalog_revision_ = catalog_revision;
        cache_.retain(keep);
        if (pane_.key && !keep(pane_.key->id)) {
            pane_ = PreviewPane{};
        }
        // A rescan is also the user's way to say a file was fixed: failures are tried again.
        cache_.retry_failed();
        if (pane_.state == ThumbnailState::Failed) {
            pane_.state = ThumbnailState::Pending;
        }
    }
    // A material edited through the material-authoring path (or its undo/redo) is stale.
    for (const assets::AssetId id : updated_materials) {
        cache_.invalidate(id);
        if (pane_.key && pane_.key->id == id) {
            pane_.state = ThumbnailState::Pending;
        }
    }
}

void PreviewState::select_pane(const std::optional<PreviewKey>& key) {
    if (key != pane_.key) {
        pane_ = PreviewPane{.key = key, .state = ThumbnailState::Pending};
    }
}

std::optional<NextPreview> PreviewState::next_preview() const {
    if (!last_frame_submitted_) {
        return std::nullopt;
    }
    if (pane_.key && pane_.state == ThumbnailState::Pending) {
        return NextPreview{.key = *pane_.key, .is_pane = true, .slot = 0};
    }
    if (const std::optional<PreviewRequest> request = cache_.next_request()) {
        return NextPreview{.key = request->key, .is_pane = false, .slot = request->slot};
    }
    return std::nullopt;
}

void PreviewState::complete(const NextPreview& preview) {
    if (preview.is_pane) {
        pane_.state = ThumbnailState::Ready;
    } else {
        cache_.complete(preview.key);
    }
}

void PreviewState::fail(const NextPreview& preview) {
    if (preview.is_pane) {
        pane_.state = ThumbnailState::Failed;
    } else {
        cache_.fail(preview.key);
    }
}

void PreviewState::clear() {
    pane_ = PreviewPane{};
    cache_.clear();
}

void PreviewState::retire(std::uintptr_t handle) {
    retired_.push_back({.handle = handle, .submitted_at = submitted_frames_});
}

std::vector<std::uintptr_t> PreviewState::take_releasable(bool everything) {
    std::vector<std::uintptr_t> released;
    std::erase_if(retired_, [&](const Retired& retired) {
        if (!everything && submitted_frames_ < retired.submitted_at + kRemovalDelayFrames) {
            return false;
        }
        released.push_back(retired.handle);
        return true;
    });
    return released;
}

} // namespace aurore::editor
