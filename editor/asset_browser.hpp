#pragma once

#include <aurore/assets/asset_catalog.hpp>
#include <aurore/assets/asset_id.hpp>
#include <aurore/assets/asset_metadata.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::editor {

// The asset browser's model (0023:T001, ADR-0022 section 1). It has no ImGui dependency, so it is
// CPU-tested; the dockable panel is `AssetBrowserPanel` (asset_browser_panel.cpp).
//
// It lists the open project's catalog: one item per cataloged asset (a model is one item, its
// primitives are not listed), in the catalog's relative-path order. The display name is the file
// stem, the project-relative path is the item's tooltip text. Nothing here writes to the catalog,
// the sidecars or the scene.

struct AssetBrowserItem {
    assets::AssetId id;
    assets::AssetKind kind = assets::AssetKind::Mesh;
    // The file name without its extension (UTF-8); a material loses ".material.json" whole.
    std::string display_name;
    // The project-relative path in generic '/' form (UTF-8): the tooltip and the search text.
    std::string path_text;
};

// The kinds the list shows. All on is the default; all off lists nothing (an explicit choice).
struct AssetKindFilter {
    bool mesh = true;
    bool material = true;
    bool texture = true;
    bool environment = true;

    [[nodiscard]] bool allows(assets::AssetKind kind) const noexcept;
    void set(assets::AssetKind kind, bool enabled) noexcept;
};

// The display name of the asset at `relative_path` (see AssetBrowserItem::display_name). A name
// that would come out empty (a dot-file) keeps the whole file name.
[[nodiscard]] std::string asset_display_name(const std::filesystem::path& relative_path,
                                             assets::AssetKind kind);

// True when every whitespace-separated token of `query` occurs in `text`. Case is folded for the
// ASCII letters only; every other byte (UTF-8 continuation bytes included) compares exactly, so
// non-ASCII text matches itself but never across cases. An empty or blank query matches all.
[[nodiscard]] bool search_matches(std::string_view text, std::string_view query);

class AssetBrowser {
public:
    // Brings the item list up to date with `catalog`. Cheap when the catalog's revision is the one
    // already listed. A rebuild keeps the search text, the kind filter and the selection, except
    // that a selected id that left the catalog is cleared (a rescan can remove it). Returns true
    // when the list was rebuilt.
    bool refresh(const assets::AssetCatalog& catalog);

    // Forgets the listed revision, so the next refresh() rebuilds even when the revision matches
    // (a different catalog object, for example).
    void reset() noexcept;

    void set_search_text(std::string_view text);
    [[nodiscard]] const std::string& search_text() const noexcept {
        return search_text_;
    }
    void set_kind_enabled(assets::AssetKind kind, bool enabled);
    [[nodiscard]] const AssetKindFilter& kind_filter() const noexcept {
        return filter_;
    }

    // The items that pass the kind filter and the search, in catalog order. The reference stays
    // valid until the next refresh(), set_search_text() or set_kind_enabled().
    [[nodiscard]] const std::vector<AssetBrowserItem>& visible() const noexcept {
        return visible_;
    }
    // Every listed item, whatever the filter.
    [[nodiscard]] std::size_t total() const noexcept {
        return items_.size();
    }

    // Selects `id` when it is listed (even if the current filter hides it) and returns true;
    // otherwise changes nothing and returns false.
    bool select(assets::AssetId id);
    void clear_selection() noexcept {
        selected_.reset();
    }
    [[nodiscard]] const std::optional<assets::AssetId>& selected() const noexcept {
        return selected_;
    }
    // The selected item, or nullptr when nothing (or nothing listed) is selected.
    [[nodiscard]] const AssetBrowserItem* selected_item() const noexcept;

private:
    void rebuild_visible();

    std::vector<AssetBrowserItem> items_;
    std::vector<AssetBrowserItem> visible_;
    std::optional<std::uint64_t> listed_revision_;
    std::string search_text_;
    AssetKindFilter filter_;
    std::optional<assets::AssetId> selected_;
};

} // namespace aurore::editor
