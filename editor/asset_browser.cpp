#include "asset_browser.hpp"

#include <aurore/assets/material_asset.hpp>

#include <algorithm>
#include <cstddef>

namespace aurore::editor {

namespace {

std::string to_text(const std::u8string& utf8) {
    return {utf8.begin(), utf8.end()};
}

char fold_ascii(char c) noexcept {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool is_blank(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

// `text` contains `token`, comparing the ASCII letters without case.
bool contains_folded(std::string_view text, std::string_view token) noexcept {
    if (token.size() > text.size()) {
        return false;
    }
    const std::size_t last_start = text.size() - token.size();
    for (std::size_t start = 0; start <= last_start; ++start) {
        std::size_t i = 0;
        while (i < token.size() && fold_ascii(text[start + i]) == fold_ascii(token[i])) {
            ++i;
        }
        if (i == token.size()) {
            return true;
        }
    }
    return false;
}

} // namespace

bool AssetKindFilter::allows(assets::AssetKind kind) const noexcept {
    switch (kind) {
    case assets::AssetKind::Mesh:
        return mesh;
    case assets::AssetKind::Material:
        return material;
    case assets::AssetKind::Texture:
        return texture;
    case assets::AssetKind::Environment:
        return environment;
    }
    return false;
}

void AssetKindFilter::set(assets::AssetKind kind, bool enabled) noexcept {
    switch (kind) {
    case assets::AssetKind::Mesh:
        mesh = enabled;
        break;
    case assets::AssetKind::Material:
        material = enabled;
        break;
    case assets::AssetKind::Texture:
        texture = enabled;
        break;
    case assets::AssetKind::Environment:
        environment = enabled;
        break;
    }
}

std::string asset_display_name(const std::filesystem::path& relative_path, assets::AssetKind kind) {
    const std::u8string file = relative_path.filename().u8string();
    std::u8string name;
    const std::u8string suffix(assets::kMaterialFileSuffix.begin(),
                               assets::kMaterialFileSuffix.end());
    if (kind == assets::AssetKind::Material && file.size() > suffix.size() &&
        file.ends_with(suffix)) {
        name = file.substr(0, file.size() - suffix.size());
    } else {
        name = relative_path.stem().u8string();
    }
    if (name.empty()) {
        name = file;
    }
    return to_text(name);
}

bool search_matches(std::string_view text, std::string_view query) {
    std::size_t i = 0;
    while (i < query.size()) {
        while (i < query.size() && is_blank(query[i])) {
            ++i;
        }
        const std::size_t begin = i;
        while (i < query.size() && !is_blank(query[i])) {
            ++i;
        }
        if (i > begin && !contains_folded(text, query.substr(begin, i - begin))) {
            return false;
        }
    }
    return true;
}

bool AssetBrowser::refresh(const assets::AssetCatalog& catalog) {
    if (listed_revision_.has_value() && *listed_revision_ == catalog.revision()) {
        return false;
    }
    items_.clear();
    items_.reserve(catalog.size());
    for (const assets::CatalogEntry& entry : catalog.entries()) {
        items_.push_back({.id = entry.id,
                          .kind = entry.kind,
                          .display_name = asset_display_name(entry.relative_path, entry.kind),
                          .path_text = to_text(entry.relative_path.generic_u8string())});
    }
    listed_revision_ = catalog.revision();
    if (selected_.has_value() && catalog.find(*selected_) == nullptr) {
        selected_.reset();
    }
    rebuild_visible();
    return true;
}

void AssetBrowser::reset() noexcept {
    listed_revision_.reset();
}

void AssetBrowser::set_search_text(std::string_view text) {
    if (search_text_ == text) {
        return;
    }
    search_text_ = std::string(text);
    rebuild_visible();
}

void AssetBrowser::set_kind_enabled(assets::AssetKind kind, bool enabled) {
    if (filter_.allows(kind) == enabled) {
        return;
    }
    filter_.set(kind, enabled);
    rebuild_visible();
}

bool AssetBrowser::select(assets::AssetId id) {
    const bool listed =
        std::ranges::any_of(items_, [&id](const AssetBrowserItem& item) { return item.id == id; });
    if (!listed) {
        return false;
    }
    selected_ = id;
    return true;
}

const AssetBrowserItem* AssetBrowser::selected_item() const noexcept {
    if (!selected_.has_value()) {
        return nullptr;
    }
    const auto it = std::ranges::find_if(
        items_, [this](const AssetBrowserItem& item) { return item.id == *selected_; });
    return it != items_.end() ? &*it : nullptr;
}

void AssetBrowser::rebuild_visible() {
    visible_.clear();
    for (const AssetBrowserItem& item : items_) {
        if (filter_.allows(item.kind) && search_matches(item.path_text, search_text_)) {
            visible_.push_back(item);
        }
    }
}

} // namespace aurore::editor
