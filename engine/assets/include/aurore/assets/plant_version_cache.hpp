#pragma once

// engine/assets - the simplified versions of plants, kept on this machine (spec
// 0050-vegetation-lod, T002; ADR-0053 Decision 2). One file per plant_versions_key, outside every
// project. The format is internal: a file that does not fit is made again, never converted, and the
// folder may be deleted at any time.

#include <aurore/assets/plant_versions.hpp>
#include <aurore/core/error.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>

namespace aurore::assets {

// The versions kept under `key`; nullopt when the file is missing, short, damaged or of another
// format.
[[nodiscard]] std::optional<PlantVersions> load_plant_versions(const std::filesystem::path& folder,
                                                               std::uint64_t key);

// Keeps `made` under `key`, creating the folder. The file appears in one step, so another process
// may read or write the same one.
[[nodiscard]] std::expected<void, core::Error>
store_plant_versions(const std::filesystem::path& folder, std::uint64_t key,
                     const PlantVersions& made);

} // namespace aurore::assets
