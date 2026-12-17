#pragma once

#include <aurore/core/error.hpp>
#include <aurore/world/terrain_data.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace aurore::scene_io {

// Sidecar data files beside a scene (ADR-0035 section 5, ADR-0037 section 7). Their byte layouts
// are fixed and need no header beyond the `.veg` one (ADR-0042 Decision 6, CORE-15):
//
//   `.r16`   heights: N * N uint16, row-major, little endian, no header. N comes from the scene's
//            Terrain entry; raw so external tools can exchange height maps (ADR-0035).
//   `.splat` weights: N * N RGBA8, row-major, one byte per layer weight, no header.
//   `.veg`   plant instances, little endian: a 16 B header {magic "AVEG", uint32 version,
//            uint32 record size, uint32 record count}, then `count` 24 B records {uint32 plant
//            type, float32 position x, y, z, float32 yaw, float32 scale}.
//
// Readers check every size against the scene entry (the terrain's sample count) or the header.

inline constexpr std::uint32_t kVegetationFileVersion = 1;
inline constexpr std::size_t kVegetationHeaderSize = 16;
inline constexpr std::size_t kVegetationRecordSize = 24;

// A sidecar's file name (ADR-0042 Decision 5): "<scene stem>.<role>.<hash16><extension>", where
// hash16 is the 16 lowercase hex digits of the FNV-1a64 of `bytes`. Unchanged data keeps its name,
// so a save writes only the files whose bytes changed. `extension` includes its dot.
[[nodiscard]] std::string content_addressed_name(std::string_view scene_stem, std::string_view role,
                                                 std::span<const std::uint8_t> bytes,
                                                 std::string_view extension);

// The `.r16` and `.splat` bytes of a terrain.
struct TerrainSidecarBytes {
    std::vector<std::uint8_t> heights;
    std::vector<std::uint8_t> weights;
};

// The sidecar bytes of a valid terrain, or an Invalid error naming what world::validate_terrain
// refuses.
[[nodiscard]] std::expected<TerrainSidecarBytes, core::Error>
encode_terrain_data(const world::Terrain& terrain);

// The `.veg` bytes of `instances` (any values; validation is the reader's).
[[nodiscard]] std::vector<std::uint8_t>
encode_vegetation_instances(std::span<const world::PlantInstance> instances);

// The `.veg` bytes of a valid vegetation, or an Invalid error naming what
// world::validate_vegetation refuses.
[[nodiscard]] std::expected<std::vector<std::uint8_t>, core::Error>
encode_vegetation_data(const world::Vegetation& vegetation);

// The instances of `.veg` bytes, or a Parse error when they are not one: a short or wrong-size
// file, a wrong magic, an unknown record size, more than world::kMaxPlantInstances records; an
// unknown version is Unsupported. The values are not checked here (validate_vegetation does, with
// the plant types).
[[nodiscard]] std::expected<std::vector<world::PlantInstance>, core::Error>
decode_vegetation_instances(std::span<const std::uint8_t> bytes);

} // namespace aurore::scene_io
