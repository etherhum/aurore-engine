#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16).

#include <cstdint>
#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include "aurore/assets/asset_id.hpp"

namespace aurore::assets {

// What a sidecar's source file is (ADR-0021 section 1). The sidecar key `"kind"` is optional: an
// absent key means Mesh, so every sidecar written before 0022 stays valid, and the writer omits
// the key for meshes so those files stay byte-identical.
enum class AssetKind : std::uint8_t {
    Mesh,
    Texture,
    Material,
    // A Radiance .hdr environment image (0024:T002, ADR-0023 section 2). Sidecar spelling
    // "environment", importer "environment_hdr". An older binary reports the sidecar as
    // UnknownKind.
    Environment,
};

[[nodiscard]] std::string_view to_string(AssetKind kind) noexcept;
// nullopt for text that is not the `to_string` spelling of a kind.
[[nodiscard]] std::optional<AssetKind> parse_asset_kind(std::string_view text) noexcept;

// Thrown by AssetMetadata's from_json for a `"kind"` that is not a known spelling (the catalog
// reports it as its own diagnostic instead of silently treating the file as a mesh).
class UnknownAssetKind : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Sidecar metadata for one imported source asset (spec.md R1) -
// persisted as `<source-file>.meta.json` alongside the source file
// (e.g. `cube.gltf` -> `cube.gltf.meta.json`), mirroring every
// surveyed peer engine's own identical sidecar-per-asset convention
// (research.md Question 1).
struct AssetMetadata {
    AssetId id;
    // FNV-1a64 hex digest of the source file's contents at the time
    // this sidecar was last written - staleness detection only this
    // milestone (spec.md's non-goals: no automatic reimport-on-change/
    // hot-reload, Phase 12b's concern). Compare against a freshly
    // computed compute_content_hash() to detect a changed source file.
    std::string content_hash;
    std::string importer_name;
    int importer_version = 1;
    AssetKind kind = AssetKind::Mesh;

    friend bool operator==(const AssetMetadata&, const AssetMetadata&) = default;
};

void to_json(nlohmann::json& j, const AssetMetadata& metadata);
void from_json(const nlohmann::json& j, AssetMetadata& metadata);

// FNV-1a64 hex digest of `path`'s current file contents. Not a
// cryptographic hash - collision resistance for staleness detection is
// a correctness property here, not a security one (plan.md's "Risks").
// Throws std::runtime_error if `path` cannot be opened for reading.
[[nodiscard]] std::string compute_content_hash(const std::filesystem::path& path);

// Replaces `path` with `text` through a temporary file in the same folder plus a rename, so a
// failure never leaves a truncated or half-written file (a sidecar or material file is reference
// data). Throws std::runtime_error, after removing the temporary file, when it cannot be written.
void write_file_atomic(const std::filesystem::path& path, std::string_view text);

// Reads `<source_path>.meta.json` if it already exists (returning its
// contents unmodified - this is the ONLY function that ever creates a
// new AssetId for a given source file, and only when no sidecar yet
// exists for it); otherwise mints a new AssetId (AssetId::generate()),
// computes `source_path`'s current content hash, records
// `importer_name`/`importer_version`, writes a fresh sidecar, and
// returns it. `kind` is only recorded in a newly minted sidecar; an existing sidecar's kind is
// returned as stored and the caller decides whether it fits. Throws std::runtime_error if
// `source_path` itself doesn't exist, or if writing a new sidecar fails.
[[nodiscard]] AssetMetadata load_or_create_sidecar(const std::filesystem::path& source_path,
                                                   const std::string& importer_name,
                                                   int importer_version,
                                                   AssetKind kind = AssetKind::Mesh);

} // namespace aurore::assets
