#include "asset_browser_panel.hpp"

#include <algorithm>
#include <array>
#include <format>

#include "asset_payload.hpp"
#include "kit/drag_drop.hpp"
#include "kit/icons.hpp"
#include "kit/paint.hpp"
#include "kit/widgets.hpp"

namespace aurore::editor {

namespace {

struct KindToggle {
    assets::AssetKind kind;
    const char* label;
};

constexpr std::array<KindToggle, 4> kKindToggles = {
    {{.kind = assets::AssetKind::Mesh, .label = "Meshes"},
     {.kind = assets::AssetKind::Material, .label = "Materials"},
     {.kind = assets::AssetKind::Texture, .label = "Textures"},
     {.kind = assets::AssetKind::Environment, .label = "Environments"}}};

constexpr kit::Vec2 kDefaultWindowSize{.x = 720.0F, .y = 260.0F};
constexpr float kSearchWidthFraction = 0.35F;
// Wide enough for "environment", the longest kind spelling.
constexpr float kKindColumnWidth = 96.0F;
constexpr float kNameColumnWeight = 2.0F;
constexpr float kPathColumnWeight = 3.0F;
// A table row holds one thumbnail; the preview pane is a column beside the list.
constexpr float kRowHeight = 52.0F;
constexpr float kRowPadding = 2.0F;
constexpr float kPaneColumnWidth = 280.0F;
constexpr float kMinPaneImage = 64.0F;

// One line of text in the middle of a thumbnail row.
void centered_text(std::string_view text, kit::Color color) {
    const kit::Vec2 at = kit::cursor();
    kit::set_cursor({.x = at.x, .y = at.y + ((kRowHeight - kit::line_height()) * 0.5F)});
    kit::text(text, color);
}

// The kind column text (ASCII literals, the same spelling as the sidecar `kind`).
const char* kind_text(assets::AssetKind kind) {
    switch (kind) {
    case assets::AssetKind::Mesh:
        return "mesh";
    case assets::AssetKind::Material:
        return "material";
    case assets::AssetKind::Texture:
        return "texture";
    case assets::AssetKind::Environment:
        return "environment";
    }
    return "";
}

// A square preview or its placeholder: the rendered image, a dim square while the preview is
// pending (or no slot is free) and a red-marked one when it failed.
void draw_preview_square(const PreviewImage& image, float size) {
    if (image.texture != ui::kNoImage) {
        kit::image(image.texture, {.x = size, .y = size});
        return;
    }
    const kit::Style& look = kit::style();
    const kit::Vec2 origin = kit::cursor();
    const kit::Rect square{
        .min_x = origin.x, .min_y = origin.y, .max_x = origin.x + size, .max_y = origin.y + size};
    const bool failed = image.state == ThumbnailState::Failed;
    const kit::Color color = failed ? look.bad : look.text_muted;
    kit::fill_rect(square, failed ? look.bad.with_alpha(50) : look.control);
    kit::draw_rect(square, failed ? look.bad : look.border);
    const char* mark = failed ? "!" : "...";
    const kit::Vec2 text = kit::text_size(mark);
    kit::draw_text(
        {.x = origin.x + ((size - text.x) * 0.5F), .y = origin.y + ((size - text.y) * 0.5F)}, mark,
        color);
    kit::space({.x = size, .y = size});
}

void draw_row(AssetBrowser& browser, AssetPreview& previews, const AssetBrowserItem& item) {
    const kit::Style& look = kit::style();
    const bool selected = browser.selected().has_value() && *browser.selected() == item.id;
    const kit::Vec2 origin = kit::cursor();
    if (kit::table_row(selected, kRowHeight)) {
        browser.select(item.id);
    }
    kit::tooltip(item.path_text);
    // The row is the drag source of the asset payload (0023:T004): the id and kind by
    // value, so a rescan before the release cannot leave it dangling. The viewport images
    // take a mesh or material; a texture can be picked up but nothing accepts it.
    if (const kit::Scope source =
            kit::drag_source(kAssetPayloadType, AssetPayload{.id = item.id, .kind = item.kind})) {
        browser.select(item.id);
        kit::text(item.display_name);
        kit::text_muted(kind_text(item.kind));
        if (!viewport_accepts_asset(item.kind)) {
            kit::text_muted("Not placeable in the scene");
        }
    }
    kit::set_cursor({.x = origin.x, .y = origin.y + kRowPadding});
    draw_preview_square(previews.thumbnail(PreviewKey{.id = item.id, .kind = item.kind}),
                        kRowHeight - (2.0F * kRowPadding));
    kit::next_cell();
    centered_text(item.display_name, look.text);
    kit::next_cell();
    centered_text(kind_text(item.kind), look.text);
    kit::next_cell();
    centered_text(item.path_text, look.text_muted);
}

void draw_table(AssetBrowser& browser, AssetPreview& previews) {
    if (browser.total() == 0) {
        kit::text("No assets in this project.");
        return;
    }
    if (browser.visible().empty()) {
        kit::text("No asset matches the search and the kind filter.");
        return;
    }
    static constexpr std::array<kit::Column, 4> kColumns = {
        {{.name = "Preview", .width = kRowHeight},
         {.name = "Name", .weight = kNameColumnWeight},
         {.name = "Kind", .width = kKindColumnWidth},
         {.name = "Path", .weight = kPathColumnWeight}}};
    if (const kit::Scope table = kit::table("##asset_table", kColumns)) {
        // Only the rows in view are drawn, so only visible previews are rendered.
        const std::vector<AssetBrowserItem>& items = browser.visible();
        kit::table_rows(items.size(), kRowHeight,
                        [&](std::size_t row) { draw_row(browser, previews, items[row]); });
    }
}

// The pane of the selected asset: the larger preview (as large as the window allows, up to the
// rendered size) and its name, kind and path.
void draw_pane(const assets::CatalogEntry& entry, const PreviewImage& image) {
    const float room = kit::available().y - (3.0F * kit::line_pitch());
    const float size = std::clamp(room, kMinPaneImage, static_cast<float>(AssetPreview::kPaneSize));
    draw_preview_square(image, size);
    kit::text(asset_display_name(entry.relative_path, entry.kind));
    kit::text_muted(kind_text(entry.kind));
    // UTF-8 like every other path of the panel (generic_string is the ANSI code page on Windows).
    const std::u8string path = entry.relative_path.generic_u8string();
    kit::text_muted(std::string(path.begin(), path.end()));
}

} // namespace

void AssetBrowserPanel::draw_toolbar(const assets::AssetCatalog& catalog,
                                     const residency::ResidencyManager& residency,
                                     const std::function<assets::RescanResult()>& rescan_project) {
    kit::next_width(kit::available().x * kSearchWidthFraction);
    if (kit::text_field("##asset_search", search_buffer_,
                        "Search: every word must match the path")) {
        browser_.set_search_text(search_buffer_.data());
    }
    for (const KindToggle& toggle : kKindToggles) {
        kit::same_line();
        bool enabled = browser_.kind_filter().allows(toggle.kind);
        if (kit::checkbox(toggle.label, enabled)) {
            browser_.set_kind_enabled(toggle.kind, enabled);
        }
    }
    kit::same_line();
    if (kit::button("Refresh", {.icon = kit::icon::kRefresh})) {
        const assets::RescanResult rescan = rescan_project();
        status_is_error_ = !rescan.ok;
        status_ = rescan.ok ? std::string("Rescanned the project's Assets folder.")
                            : "Rescan failed, the list is unchanged: " + rescan.detail;
        browser_.refresh(catalog);
    }

    const residency::Stats stats = residency.stats();
    std::string count = std::format(
        "{} of {} assets; {} of {} MiB loaded", browser_.visible().size(), browser_.total(),
        stats.resident_bytes >> 20U, residency.budget().memory_bytes >> 20U);
    if (stats.loading != 0) {
        count += std::format(", {} loading", stats.loading);
    }
    kit::text_muted(count);
    if (!status_.empty()) {
        kit::same_line();
        kit::text(status_, status_is_error_ ? kit::style().bad : kit::style().text_muted);
    }
}

void AssetBrowserPanel::draw(const assets::AssetCatalog& catalog,
                             const residency::ResidencyManager& residency,
                             const std::function<assets::RescanResult()>& rescan_project,
                             AssetPreview& previews, bool& open) {
    if (!open) {
        return;
    }
    // Only used when the window has no saved placement (an existing imgui.ini keeps its own).
    if (const kit::Scope window =
            kit::window("Assets", {.open = &open, .size = kDefaultWindowSize})) {
        browser_.refresh(catalog);
        draw_toolbar(catalog, residency, rescan_project);

        // The selected asset's key; the pane shows its preview while it exists in the catalog.
        std::optional<PreviewKey> selected_key;
        const assets::CatalogEntry* selected_entry =
            browser_.selected() ? catalog.find(*browser_.selected()) : nullptr;
        if (selected_entry != nullptr) {
            selected_key = PreviewKey{.id = selected_entry->id, .kind = selected_entry->kind};
        }
        const PreviewImage pane = previews.pane(selected_key, kit::density());

        const float pane_width = selected_entry != nullptr ? kPaneColumnWidth : 0.0F;
        {
            const kit::Scope list = kit::child("##asset_list", {.x = -pane_width, .y = 0.0F});
            draw_table(browser_, previews);
        }
        if (selected_entry != nullptr) {
            kit::same_line();
            const kit::Scope details = kit::child("##asset_pane", {}, true);
            draw_pane(*selected_entry, pane);
        }
    }
}

} // namespace aurore::editor
