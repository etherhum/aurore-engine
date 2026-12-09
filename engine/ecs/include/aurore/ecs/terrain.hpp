#pragma once

// The terrain component (ADR-0035 sections 1, 2, 4 and 5; 0037:T001). Data only: the height field,
// its layer weights and the settings that describe how it is generated, shaded and saved. The
// logic (generation, import, normals, rules, chunk meshes, sidecar files, validation) lives in
// `aurore::scene` (terrain.hpp); the renderer (0037:T002) and the physics backend (0037:T001a)
// read this component.

#include <aurore/assets/asset_id.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace aurore::ecs {

// Layers of a terrain (ADR-0035 section 2): dirt, grass, rock and one spare, one RGBA8 weight map.
inline constexpr std::uint32_t kTerrainLayerCount = 4;
inline constexpr std::uint32_t kTerrainDirtLayer = 0;
inline constexpr std::uint32_t kTerrainGrassLayer = 1;
inline constexpr std::uint32_t kTerrainRockLayer = 2;

// One material layer: the bindless-resolved texture assets of its maps (a null id: the shader's
// neutral value), the tiling size of one texture repeat in meters, the height-blend contrast in
// [0, 1] and whether steep slopes use triplanar projection.
struct TerrainLayer {
    assets::AssetId base_color;
    assets::AssetId normal;
    assets::AssetId roughness;
    assets::AssetId height;
    float tiling_meters = 4.0F;
    float blend_contrast = 0.5F;
    bool triplanar = false;
    friend bool operator==(const TerrainLayer&, const TerrainLayer&) = default;
};

// The slope and height rules that fill the weight map (ADR-0035 section 2): rock ramps in from
// `rock_slope_min_degrees` to `rock_slope_max_degrees`; grass fades out from the grass slope range
// and from the grass height range (a fraction of the height scale, 0 the lowest sample); dirt takes
// the rest. Each range needs min < max.
struct TerrainRules {
    float rock_slope_min_degrees = 28.0F;
    float rock_slope_max_degrees = 40.0F;
    float grass_slope_min_degrees = 12.0F;
    float grass_slope_max_degrees = 26.0F;
    float grass_height_min = 0.6F;
    float grass_height_max = 0.8F;
    friend bool operator==(const TerrainRules&, const TerrainRules&) = default;
};

// The procedural generator's parameters (ADR-0035 section 4): fractal Brownian motion of gradient
// noise, normalized to the full height range. Deterministic for a seed on every platform.
struct TerrainGenerator {
    std::uint32_t seed = 1;
    std::uint32_t octaves = 6;
    float wavelength_meters = 256.0F; // the first octave's feature size
    float persistence = 0.5F;         // amplitude factor per octave, (0, 1)
    float lacunarity = 2.0F;          // frequency factor per octave, (1, 4]
    friend bool operator==(const TerrainGenerator&, const TerrainGenerator&) = default;
};

// A square height field centred on its entity's translation (rotation and scale are not applied,
// ADR-0035 section 1). `sample_count` N per side is 2^k + 1 with N - 1 a multiple of the chunk size
// (scene::kTerrainChunkQuads), between scene::kMinTerrainSampleCount and
// scene::kMaxTerrainSampleCount. Sample (x, z) sits at local ((x - (N - 1) / 2) * spacing,
// heights[z * N + x] / 65535 * height_scale, (z - (N - 1) / 2) * spacing). `weights` holds four
// bytes per sample (layers 0-3) summing to 255. A component with data of the wrong size is
// invalid (scene::validate_terrain).
struct Terrain {
    std::uint32_t sample_count = 513;
    float spacing = 1.0F;       // meters between samples
    float height_scale = 60.0F; // meters for the full 16-bit range
    std::array<TerrainLayer, kTerrainLayerCount> layers{};
    TerrainRules rules{};
    TerrainGenerator generator{};
    std::vector<std::uint16_t> heights; // N * N, row-major by z
    std::vector<std::uint8_t> weights;  // N * N * 4
    friend bool operator==(const Terrain&, const Terrain&) = default;
};

} // namespace aurore::ecs
