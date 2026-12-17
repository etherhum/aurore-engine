#pragma once

// engine/assets - derived asset catalog (spec 0020-project-assets-static-import, T001;
// ADR-0019 section 1, human-approved 2026-10-15).
//
// The `.meta.json` sidecar next to each source file stays the ONLY persistent identity record
// (ADR-0011). The catalog is an in-memory index rebuilt from those sidecars: it maps an AssetId to
// the source path relative to a project's Assets/ folder. Nothing is written by scanning, no
// catalog file exists, and scene files keep storing only AssetIds.

#include <aurore/assets/asset_metadata.hpp>
#include <aurore/core/asset_id.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace aurore::assets {

struct CatalogEntry {
    core::AssetId id;
    // Source file path relative to the scanned Assets/ folder (generic '/' separators when
    // rendered with core::to_generic_utf8()). The sidecar is this path plus ".meta.json".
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
        // The sidecar's `kind` is not "mesh", "texture", "material" or "environment" (ADR-0021
        // section 1,
        // ADR-0023 section 2); it is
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

    [[nodiscard]] const CatalogEntry* find(core::AssetId id) const noexcept;
    // Exact match (after lexical normalization) of a source path relative to Assets/.
    [[nodiscard]] const CatalogEntry* find_path(const std::filesystem::path& relative_path) const;
    // Every entry of `kind`, ordered by relative path (generic UTF-8 form), so a listing is
    // deterministic. Entries are copies: later add() calls do not affect the result.
    [[nodiscard]] std::vector<CatalogEntry> entries_of_kind(AssetKind kind) const;
    // Every entry of every kind, ordered by relative path (generic UTF-8 form) exactly like
    // entries_of_kind, so a browser can list the catalog without copying and sorting per call
    // (ADR-0022 section 1). The view is rebuilt lazily after add()/replace() and the reference
    // stays valid until the next add()/replace(). Main-thread only, like the whole catalog (the
    // lazy rebuild mutates a cache inside a const call).
    [[nodiscard]] const std::vector<CatalogEntry>& entries() const;
    // Increments on every successful add() and on every replace(), so a consumer that remembers
    // the revision it last listed can tell that the catalog changed without comparing entries.
    // A scanned catalog starts at 0; it is only meaningful when compared with itself over time.
    [[nodiscard]] std::uint64_t revision() const noexcept {
        return revision_;
    }

    // Adds the entry of a source file that was imported at runtime (its sidecar already exists
    // beside it), so the catalog stays equal to what a rescan would produce. Returns false and
    // changes nothing when `id` or `relative_path` is already in the catalog.
    bool add(core::AssetId id, const std::filesystem::path& relative_path, AssetKind kind);

    // Replaces the whole content (entries and diagnostics) with `fresh`, typically the result of
    // a new scan, and advances the revision past this catalog's own: a replacement must never
    // reuse a revision an observer may already have listed.
    void replace(AssetCatalog&& fresh) noexcept;

    [[nodiscard]] std::size_t size() const noexcept {
        return by_id_.size();
    }
    [[nodiscard]] const std::vector<CatalogDiagnostic>& diagnostics() const noexcept {
        return diagnostics_;
    }

private:
    std::unordered_map<core::AssetId, CatalogEntry> by_id_;
    // Lossless UTF-8 generic form of the normalized relative source path.
    std::unordered_map<std::u8string, core::AssetId> by_path_;
    std::vector<CatalogDiagnostic> diagnostics_;
    std::uint64_t revision_ = 0;
    // The lazily built entries() view; `sorted_valid_` is cleared by every mutation.
    mutable std::vector<CatalogEntry> sorted_;
    mutable bool sorted_valid_ = false;
};

} // namespace aurore::assets
