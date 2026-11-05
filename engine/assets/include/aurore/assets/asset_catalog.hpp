#pragma once

// engine/assets - derived asset catalog (spec 0020-project-assets-static-import, T001;
// ADR-0019 section 1, human-approved 2026-10-15).
//
// The `.meta.json` sidecar next to each source file stays the ONLY persistent identity record
// (ADR-0011). The catalog is an in-memory index rebuilt from those sidecars: it maps an AssetId to
// the source path relative to a project's Assets/ folder. Nothing is written by scanning, no
// catalog file exists, and scene files keep storing only AssetIds.

#include <aurore/assets/asset_id.hpp>
#include <aurore/assets/asset_metadata.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace aurore::assets {

struct CatalogEntry {
    AssetId id;
    // Source file path relative to the scanned Assets/ folder (generic '/' separators when
    // rendered with generic_string()). The sidecar is this path plus ".meta.json".
    std::filesystem::path relative_path;
    // The sidecar's `kind` (absent in the sidecar = Mesh).
    AssetKind kind = AssetKind::Mesh;
};

// A problem found while scanning; the scan itself never throws for a bad sidecar.
struct CatalogDiagnostic {
    enum class Kind : std::uint8_t {
        // Another sidecar (earlier in sorted relative-path order) already claims this id; the
        // later sidecar is ignored.
        DuplicateId,
        // The sidecar could not be parsed, lacks a required key, has a null id or has no source
        // name; it is skipped.
        CorruptSidecar,
        // The sidecar's `kind` is not "mesh", "texture" or "material" (ADR-0021 section 1); it is
        // skipped, never silently treated as a mesh.
        UnknownKind,
    };
    Kind kind;
    // Sidecar path relative to the scanned Assets/ folder.
    std::filesystem::path sidecar;
    std::string detail;
};

class AssetCatalog {
public:
    // Scans `assets_dir` recursively (symlinked directories are not followed) for `*.meta.json`
    // sidecars in sorted relative-path order, so duplicate-id handling is deterministic: the first
    // sidecar wins, every later one produces a DuplicateId diagnostic (also logged as a warning).
    // A sidecar whose source file is missing still yields an entry; the missing source is
    // reported at resolution time. Throws std::runtime_error if `assets_dir` cannot be iterated.
    [[nodiscard]] static AssetCatalog scan(const std::filesystem::path& assets_dir);

    [[nodiscard]] const CatalogEntry* find(AssetId id) const noexcept;
    // Exact match (after lexical normalization) of a source path relative to Assets/.
    [[nodiscard]] const CatalogEntry* find_path(const std::filesystem::path& relative_path) const;
    // Every entry of `kind`, ordered by relative path (generic UTF-8 form), so a listing is
    // deterministic. Entries are copies: later add() calls do not affect the result.
    [[nodiscard]] std::vector<CatalogEntry> entries_of_kind(AssetKind kind) const;

    // Adds the entry of a source file that was imported at runtime (its sidecar already exists
    // beside it), so the catalog stays equal to what a rescan would produce. Returns false and
    // changes nothing when `id` or `relative_path` is already in the catalog.
    bool add(AssetId id, const std::filesystem::path& relative_path, AssetKind kind);

    [[nodiscard]] std::size_t size() const noexcept {
        return by_id_.size();
    }
    [[nodiscard]] const std::vector<CatalogDiagnostic>& diagnostics() const noexcept {
        return diagnostics_;
    }

private:
    std::unordered_map<AssetId, CatalogEntry> by_id_;
    // Lossless UTF-8 generic form of the normalized relative source path.
    std::unordered_map<std::u8string, AssetId> by_path_;
    std::vector<CatalogDiagnostic> diagnostics_;
};

} // namespace aurore::assets
