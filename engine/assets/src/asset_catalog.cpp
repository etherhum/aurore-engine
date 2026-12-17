#include "aurore/assets/asset_catalog.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string_view>
#include <system_error>

#include "aurore/assets/asset_metadata.hpp"

namespace aurore::assets {

namespace {

// Names are handled in the platform's native encoding (UTF-16 on Windows): converting through
// path::string() would replace characters outside the ANSI code page and break non-ASCII files.
using NativeString = std::filesystem::path::string_type;

const NativeString& sidecar_suffix() {
    static const NativeString suffix = std::filesystem::path(".meta.json").native();
    return suffix;
}

bool is_sidecar_name(const NativeString& filename) {
    const NativeString& suffix = sidecar_suffix();
    return std::basic_string_view<NativeString::value_type>(filename).ends_with(suffix);
}

// Lossless, platform-independent key/ordering form of a relative path.
std::u8string path_key(const std::filesystem::path& relative_path) {
    return relative_path.lexically_normal().generic_u8string();
}

} // namespace

AssetCatalog AssetCatalog::scan(const std::filesystem::path& assets_dir) {
    std::error_code ec;
    std::vector<std::filesystem::path> sidecars; // relative to assets_dir
    std::filesystem::recursive_directory_iterator it(
        assets_dir, std::filesystem::directory_options::skip_permission_denied, ec);
    if (ec) {
        throw std::runtime_error("AssetCatalog::scan: cannot read " + core::to_utf8(assets_dir) +
                                 ": " + ec.message());
    }
    const std::filesystem::recursive_directory_iterator end;
    while (it != end) {
        std::error_code type_ec;
        if (it->is_regular_file(type_ec) && is_sidecar_name(it->path().filename().native())) {
            sidecars.push_back(it->path().lexically_relative(assets_dir));
        }
        // An increment failure may turn `it` into end(), so the error is checked right here
        // rather than at the top of the next iteration: a partial scan must not look complete.
        it.increment(ec);
        if (ec) {
            throw std::runtime_error("AssetCatalog::scan: error while reading " +
                                     core::to_utf8(assets_dir) + ": " + ec.message());
        }
    }
    std::ranges::sort(sidecars, [](const std::filesystem::path& a, const std::filesystem::path& b) {
        return path_key(a) < path_key(b);
    });

    AssetCatalog catalog;
    const auto reject = [&catalog](CatalogDiagnostic::Kind kind,
                                   const std::filesystem::path& sidecar, std::string detail) {
        AURORE_LOG_WARN("Assets", "Catalog: {} ({})", core::to_generic_utf8(sidecar), detail);
        catalog.diagnostics_.push_back(
            {.kind = kind, .sidecar = sidecar, .detail = std::move(detail)});
    };

    for (const std::filesystem::path& sidecar : sidecars) {
        const NativeString filename = sidecar.filename().native();
        const NativeString source_name =
            filename.substr(0, filename.size() - sidecar_suffix().size());
        if (source_name.empty()) {
            reject(CatalogDiagnostic::Kind::CorruptSidecar, sidecar, "sidecar has no source name");
            continue;
        }

        AssetMetadata metadata;
        try {
            std::ifstream file(assets_dir / sidecar);
            if (!file.is_open()) {
                throw std::runtime_error("cannot open the sidecar");
            }
            metadata = nlohmann::json::parse(file).get<AssetMetadata>();
        } catch (const UnknownAssetKind& e) {
            reject(CatalogDiagnostic::Kind::UnknownKind, sidecar, e.what());
            continue;
        } catch (const std::exception& e) {
            reject(CatalogDiagnostic::Kind::CorruptSidecar, sidecar, e.what());
            continue;
        }
        if (metadata.id.is_null()) {
            reject(CatalogDiagnostic::Kind::CorruptSidecar, sidecar, "sidecar has a null id");
            continue;
        }

        std::filesystem::path source = sidecar.parent_path();
        source /= source_name;
        const auto existing = catalog.by_id_.find(metadata.id);
        if (existing != catalog.by_id_.end()) {
            reject(CatalogDiagnostic::Kind::DuplicateId, sidecar,
                   "id " + metadata.id.to_string() + " is already used by " +
                       core::to_generic_utf8(existing->second.relative_path) +
                       "; this sidecar is ignored");
            continue;
        }
        catalog.by_path_.emplace(path_key(source), metadata.id);
        catalog.by_id_.emplace(
            metadata.id,
            CatalogEntry{.id = metadata.id, .relative_path = source, .kind = metadata.kind});
    }
    return catalog;
}

const CatalogEntry* AssetCatalog::find(core::AssetId id) const noexcept {
    const auto it = by_id_.find(id);
    return it != by_id_.end() ? &it->second : nullptr;
}

const CatalogEntry* AssetCatalog::find_path(const std::filesystem::path& relative_path) const {
    const auto it = by_path_.find(path_key(relative_path));
    return it != by_path_.end() ? find(it->second) : nullptr;
}

const std::vector<CatalogEntry>& AssetCatalog::entries() const {
    if (!sorted_valid_) {
        sorted_.clear();
        sorted_.reserve(by_id_.size());
        for (const auto& [id, entry] : by_id_) {
            sorted_.push_back(entry);
        }
        std::ranges::sort(sorted_, [](const CatalogEntry& a, const CatalogEntry& b) {
            return path_key(a.relative_path) < path_key(b.relative_path);
        });
        sorted_valid_ = true;
    }
    return sorted_;
}

std::vector<CatalogEntry> AssetCatalog::entries_of_kind(AssetKind kind) const {
    std::vector<CatalogEntry> result;
    for (const CatalogEntry& entry : entries()) {
        if (entry.kind == kind) {
            result.push_back(entry);
        }
    }
    return result;
}

bool AssetCatalog::add(core::AssetId id, const std::filesystem::path& relative_path,
                       AssetKind kind) {
    if (by_id_.contains(id) || !by_path_.emplace(path_key(relative_path), id).second) {
        return false;
    }
    by_id_.emplace(
        id,
        CatalogEntry{.id = id, .relative_path = relative_path.lexically_normal(), .kind = kind});
    ++revision_;
    sorted_valid_ = false;
    return true;
}

void AssetCatalog::replace(AssetCatalog&& fresh) noexcept {
    const std::uint64_t next_revision = revision_ + 1;
    *this = std::move(fresh);
    revision_ = next_revision;
    sorted_valid_ = false;
}

} // namespace aurore::assets
