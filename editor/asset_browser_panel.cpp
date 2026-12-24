#include "asset_browser_panel.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <imgui.h>

#include "asset_payload.hpp"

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

constexpr ImVec2 kDefaultWindowSize{720.0F, 260.0F};
constexpr float kSearchWidthFraction = 0.35F;
// Wide enough for "environment", the longest kind spelling.
constexpr float kKindColumnWidth = 96.0F;
constexpr float kNameColumnWeight = 2.0F;
constexpr float kPathColumnWeight = 3.0F;
constexpr ImVec4 kErrorColor{1.0F, 0.45F, 0.35F, 1.0F};
constexpr ImVec4 kInfoColor{0.6F, 0.6F, 0.6F, 1.0F};
// A table row holds one thumbnail; the preview pane is a column beside the list.
constexpr float kRowHeight = 52.0F;
constexpr float kRowPadding = 2.0F;
constexpr float kPaneColumnWidth = 280.0F;
constexpr float kMinPaneImage = 64.0F;
constexpr ImU32 kPendingFill = IM_COL32(40, 40, 46, 255);
constexpr ImU32 kPendingBorder = IM_COL32(110, 110, 120, 255);
constexpr ImU32 kFailedFill = IM_COL32(60, 28, 28, 255);
constexpr ImU32 kFailedColor = IM_COL32(230, 110, 90, 255);

// Moves the cursor down so one line of text sits in the middle of a thumbnail row.
void center_text_vertically() {
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (kRowHeight - ImGui::GetTextLineHeight()) * 0.5F);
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
    if (image.texture != 0) {
        ImGui::Image(image.texture, ImVec2(size, size));
        return;
    }
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 corner{origin.x + size, origin.y + size};
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    const bool failed = image.state == ThumbnailState::Failed;
    draw_list->AddRectFilled(origin, corner, failed ? kFailedFill : kPendingFill);
    draw_list->AddRect(origin, corner, failed ? kFailedColor : kPendingBorder);
    const char* mark = failed ? "!" : "...";
    const ImVec2 text_size = ImGui::CalcTextSize(mark);
    draw_list->AddText(
        ImVec2(origin.x + (size - text_size.x) * 0.5F, origin.y + (size - text_size.y) * 0.5F),
        failed ? kFailedColor : kPendingBorder, mark);
    ImGui::Dummy(ImVec2(size, size));
}

void draw_rows(AssetBrowser& browser, AssetPreview& previews) {
    const std::vector<AssetBrowserItem>& items = browser.visible();
    ImGuiListClipper clipper;
    // A table row is the Selectable plus the cell padding above and below it.
    clipper.Begin(static_cast<int>(items.size()),
                  kRowHeight + 2.0F * ImGui::GetStyle().CellPadding.y);
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const AssetBrowserItem& item = items[static_cast<std::size_t>(row)];
            ImGui::TableNextRow(ImGuiTableRowFlags_None, kRowHeight);
            ImGui::TableSetColumnIndex(0);
            ImGui::PushID(row);
            const bool selected = browser.selected().has_value() && *browser.selected() == item.id;
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            // The row is an empty-label Selectable plus the name as plain text: a label would
            // treat a "##" inside a file name as an ImGui ID separator and cut the name.
            if (ImGui::Selectable("##row", selected, ImGuiSelectableFlags_SpanAllColumns,
                                  ImVec2(0.0F, kRowHeight))) {
                browser.select(item.id);
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
                ImGui::SetTooltip("%s", item.path_text.c_str());
            }
            // The row is the drag source of the asset payload (0023:T004): the id and kind by
            // value, so a rescan before the release cannot leave it dangling. The viewport images
            // take a mesh or material; a texture can be picked up but nothing accepts it.
            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
                const AssetPayload payload{.id = item.id, .kind = item.kind};
                ImGui::SetDragDropPayload(kAssetPayloadType, &payload, sizeof(payload));
                browser.select(item.id);
                ImGui::TextUnformatted(item.display_name.c_str());
                ImGui::TextDisabled("%s", kind_text(item.kind));
                if (!viewport_accepts_asset(item.kind)) {
                    ImGui::TextDisabled("Not placeable in the scene");
                }
                ImGui::EndDragDropSource();
            }
            // Only the rows the clipper shows are touched, so only visible previews are rendered.
            ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + kRowPadding));
            draw_preview_square(previews.thumbnail(PreviewKey{.id = item.id, .kind = item.kind}),
                                kRowHeight - 2.0F * kRowPadding);
            ImGui::PopID();
            ImGui::TableSetColumnIndex(1);
            center_text_vertically();
            ImGui::TextUnformatted(item.display_name.c_str());
            ImGui::TableSetColumnIndex(2);
            center_text_vertically();
            ImGui::TextUnformatted(kind_text(item.kind));
            ImGui::TableSetColumnIndex(3);
            center_text_vertically();
            ImGui::TextDisabled("%s", item.path_text.c_str());
        }
    }
}

void draw_table(AssetBrowser& browser, AssetPreview& previews) {
    if (browser.total() == 0) {
        ImGui::TextUnformatted("No assets in this project.");
        return;
    }
    if (browser.visible().empty()) {
        ImGui::TextUnformatted("No asset matches the search and the kind filter.");
        return;
    }
    if (!ImGui::BeginTable("##asset_table", 4,
                           ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                               ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
        return;
    }
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Preview", ImGuiTableColumnFlags_WidthFixed, kRowHeight);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, kNameColumnWeight);
    ImGui::TableSetupColumn("Kind", ImGuiTableColumnFlags_WidthFixed, kKindColumnWidth);
    ImGui::TableSetupColumn("Path", ImGuiTableColumnFlags_WidthStretch, kPathColumnWeight);
    ImGui::TableHeadersRow();
    draw_rows(browser, previews);
    ImGui::EndTable();
}

// The pane of the selected asset: the larger preview (as large as the window allows, up to the
// rendered size) and its name, kind and path.
void draw_pane(const assets::CatalogEntry& entry, const PreviewImage& image) {
    const float room =
        ImGui::GetContentRegionAvail().y - 3.0F * ImGui::GetTextLineHeightWithSpacing();
    const float size = std::clamp(room, kMinPaneImage, static_cast<float>(AssetPreview::kPaneSize));
    draw_preview_square(image, size);
    ImGui::TextUnformatted(asset_display_name(entry.relative_path, entry.kind).c_str());
    ImGui::TextDisabled("%s", kind_text(entry.kind));
    // UTF-8 like every other path of the panel (generic_string is the ANSI code page on Windows).
    const std::u8string path = entry.relative_path.generic_u8string();
    ImGui::TextDisabled("%s", std::string(path.begin(), path.end()).c_str());
}

} // namespace

void AssetBrowserPanel::draw_toolbar(const assets::AssetCatalog& catalog,
                                     const residency::ResidencyManager& residency,
                                     const std::function<assets::RescanResult()>& rescan_project) {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * kSearchWidthFraction);
    if (ImGui::InputTextWithHint("##asset_search", "Search: every word must match the path",
                                 search_buffer_.data(), search_buffer_.size())) {
        browser_.set_search_text(search_buffer_.data());
    }
    for (const KindToggle& toggle : kKindToggles) {
        ImGui::SameLine();
        bool enabled = browser_.kind_filter().allows(toggle.kind);
        if (ImGui::Checkbox(toggle.label, &enabled)) {
            browser_.set_kind_enabled(toggle.kind, enabled);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) {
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
    ImGui::TextDisabled("%s", count.c_str());
    if (!status_.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(status_is_error_ ? kErrorColor : kInfoColor, "%s", status_.c_str());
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
    ImGui::SetNextWindowSize(kDefaultWindowSize, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Assets", &open)) {
        browser_.refresh(catalog);
        draw_toolbar(catalog, residency, rescan_project);

        // The selected asset's key; the pane shows its preview while it exists in the catalog.
        std::optional<PreviewKey> selected_key;
        const assets::CatalogEntry* selected_entry =
            browser_.selected() ? catalog.find(*browser_.selected()) : nullptr;
        if (selected_entry != nullptr) {
            selected_key = PreviewKey{.id = selected_entry->id, .kind = selected_entry->kind};
        }
        const PreviewImage pane =
            previews.pane(selected_key, ImGui::GetIO().DisplayFramebufferScale.x);

        const float pane_width = selected_entry != nullptr ? kPaneColumnWidth : 0.0F;
        ImGui::BeginChild("##asset_list", ImVec2(-pane_width, 0.0F));
        draw_table(browser_, previews);
        ImGui::EndChild();
        if (selected_entry != nullptr) {
            ImGui::SameLine();
            ImGui::BeginChild("##asset_pane", ImVec2(0.0F, 0.0F), ImGuiChildFlags_Borders);
            draw_pane(*selected_entry, pane);
            ImGui::EndChild();
        }
    }
    ImGui::End();
}

} // namespace aurore::editor
