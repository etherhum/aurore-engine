#pragma once

#include <aurore/assets/asset_database.hpp>
#include <aurore/residency/residency_manager.hpp>

#include <array>
#include <cstddef>
#include <functional>
#include <string>

#include "asset_browser.hpp"
#include "asset_preview.hpp"

namespace aurore::editor {

// The dockable "Assets" window (0023:T001, ADR-0022 sections 1 and 7): a search box, a kind
// filter, a Refresh button and the project's assets as a table (thumbnail, name, kind, path),
// with a preview pane for the selected asset (0023:T003). It owns the ImGui-free AssetBrowser
// model and the text buffer ImGui edits; all behavior (listing, search, filter, selection) lives
// in the model and the previews come from the AssetPreview owner. Each row is the drag source of
// the AURORE_ASSET payload (asset_payload.hpp) that the viewport images accept (0023:T004).
class AssetBrowserPanel {
public:
    // Draws the window while `open`; the close button clears it. Call once per frame between
    // kit::begin_frame() and kit::end_frame(), after AssetPreview::begin_frame.
    void draw(const assets::AssetCatalog& catalog, const residency::ResidencyManager& residency,
              const std::function<assets::RescanResult()>& rescan_project, AssetPreview& previews,
              bool& open);

    [[nodiscard]] const AssetBrowser& browser() const noexcept {
        return browser_;
    }

private:
    static constexpr std::size_t kSearchBufferSize = 256;

    void draw_toolbar(const assets::AssetCatalog& catalog,
                      const residency::ResidencyManager& residency,
                      const std::function<assets::RescanResult()>& rescan_project);

    AssetBrowser browser_;
    std::array<char, kSearchBufferSize> search_buffer_{};
    // The outcome of the last Refresh press, shown under the toolbar.
    std::string status_;
    bool status_is_error_ = false;
};

} // namespace aurore::editor
