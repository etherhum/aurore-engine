#pragma once

// engine/assets - the asset-identity module (spec 0014-asset-pipeline-
// foundation, Phase 12a, human-approved 2026-09-16).

#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <string>

#include "aurore/assets/asset_id.hpp"

namespace aurore::assets {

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

    friend bool operator==(const AssetMetadata&, const AssetMetadata&) = default;
};

void to_json(nlohmann::json& j, const AssetMetadata& metadata);
void from_json(const nlohmann::json& j, AssetMetadata& metadata);

// FNV-1a64 hex digest of `path`'s current file contents. Not a
// cryptographic hash - collision resistance for staleness detection is
// a correctness property here, not a security one (plan.md's "Risks").
// Throws std::runtime_error if `path` cannot be opened for reading.
[[nodiscard]] std::string compute_content_hash(const std::filesystem::path& path);

// Reads `<source_path>.meta.json` if it already exists (returning its
// contents unmodified - this is the ONLY function that ever creates a
// new AssetId for a given source file, and only when no sidecar yet
// exists for it); otherwise mints a new AssetId (AssetId::generate()),
// computes `source_path`'s current content hash, records
// `importer_name`/`importer_version`, writes a fresh sidecar, and
// returns it. Throws std::runtime_error if `source_path` itself
// doesn't exist, or if writing a new sidecar fails.
[[nodiscard]] AssetMetadata load_or_create_sidecar(const std::filesystem::path& source_path,
                                                   const std::string& importer_name,
                                                   int importer_version);

} // namespace aurore::assets
