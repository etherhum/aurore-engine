#pragma once

// Terrain data logic (ADR-0035 sections 1, 2, 4 and 5; 0037:T001): validation, the procedural
// generator, height-image import, sampling and normals, the slope/height rules that fill the
// weight map, the chunk meshes with their continuous-LOD morph heights, the sidecar data files and
// the one-terrain-per-scene choice. CPU only and window-free; the renderer (0037:T002) uploads the
// chunk meshes and the physics backend (0037:T001a) builds its height field from the samples.

#include <aurore/assets/height_image.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/terrain.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace aurore::scene {

// Quads per chunk side and LOD levels per chunk (64, 32, 16 and 8 quads per side).
inline constexpr std::uint32_t kTerrainChunkQuads = 64;
inline constexpr std::uint32_t kTerrainLodCount = 4;
// Accepted samples per side: 2^k + 1 in [65, 2049] (one to 32 chunks per side).
inline constexpr std::uint32_t kMinTerrainSampleCount = 65;
inline constexpr std::uint32_t kMaxTerrainSampleCount = 2049;
// Accepted spacing and height scale, meters.
inline constexpr float kMinTerrainSpacing = 0.05F;
inline constexpr float kMaxTerrainSpacing = 64.0F;
inline constexpr float kMaxTerrainHeightScale = 8192.0F;
// Accepted generator octaves.
inline constexpr std::uint32_t kMaxTerrainOctaves = 12;
// Floats per vertex of the attribute stream (normal xyz, uv, tangent xyzw): the 36 B stream 1 of
// scene_renderer::Draw.
inline constexpr std::size_t kTerrainAttributeFloats = 9;

// True for 2^k + 1 in [kMinTerrainSampleCount, kMaxTerrainSampleCount].
[[nodiscard]] bool valid_terrain_sample_count(std::uint32_t sample_count) noexcept;

// Checks every setting (sample count, spacing, height scale, layers, rules, generator); the data
// is not looked at. The error names the first unusable value.
[[nodiscard]] std::expected<void, std::string>
validate_terrain_settings(const ecs::Terrain& terrain);

// validate_terrain_settings plus the data: N * N heights and N * N * 4 weights.
[[nodiscard]] std::expected<void, std::string> validate_terrain(const ecs::Terrain& terrain);

// Fractal Brownian motion of 2D gradient noise over the terrain's sample positions, normalized to
// the full 16-bit range (a flat result is all 0). Deterministic for the inputs. Preconditions:
// valid sample count, spacing and generator (validate_terrain_settings).
[[nodiscard]] std::vector<std::uint16_t>
generate_terrain_heights(std::uint32_t sample_count, float spacing,
                         const ecs::TerrainGenerator& generator);

// `settings` with heights from its generator and weights from its rules. Precondition:
// validate_terrain_settings(settings) succeeds.
[[nodiscard]] ecs::Terrain make_generated_terrain(ecs::Terrain settings);

// `settings` with the image's samples as heights (the sample count becomes the image's side) and
// weights from its rules. Refuses a non-square image or a side that is not a valid sample count,
// and settings that are otherwise invalid.
[[nodiscard]] std::expected<ecs::Terrain, std::string>
make_imported_terrain(ecs::Terrain settings, const assets::HeightImage& image);

// The side length in meters, (N - 1) * spacing.
[[nodiscard]] float terrain_extent(const ecs::Terrain& terrain) noexcept;

// Height in meters of sample (x, z). Preconditions: valid terrain, x and z < N.
[[nodiscard]] float terrain_sample_height(const ecs::Terrain& terrain, std::uint32_t x,
                                          std::uint32_t z) noexcept;

// Local position of sample (x, z) (centred on the entity, ecs::Terrain).
[[nodiscard]] core::Vec3 terrain_sample_position(const ecs::Terrain& terrain, std::uint32_t x,
                                                 std::uint32_t z) noexcept;

// Unit normal at sample (x, z) from central differences (one-sided on the border).
[[nodiscard]] core::Vec3 terrain_sample_normal(const ecs::Terrain& terrain, std::uint32_t x,
                                               std::uint32_t z) noexcept;

// The surface at a terrain-local (x, z): its height in meters on the two triangles of the cell,
// split along its (x0, z0)-(x1, z1) diagonal like the drawn chunks and the collision; the slope of
// that triangle in degrees; and the layer weights interpolated bilinearly from the cell's four
// samples as fractions in [0, 1] (all 0 without weight data). nullopt outside the terrain, for a
// non-finite position or for unusable heights.
struct TerrainSurfacePoint {
    float height = 0.0F;
    float slope_degrees = 0.0F;
    std::array<float, ecs::kTerrainLayerCount> weights{};
};
[[nodiscard]] std::optional<TerrainSurfacePoint>
terrain_surface_at(const ecs::Terrain& terrain, float local_x, float local_z) noexcept;

// terrain_surface_at's height (used by the editor's brushes and the vegetation re-snap).
[[nodiscard]] std::optional<float> terrain_height_at(const ecs::Terrain& terrain, float local_x,
                                                     float local_z) noexcept;

// The rule weights of one sample (layers 0-3, summing to 255) for its slope in degrees and its
// height as a fraction [0, 1] of the 16-bit range. Precondition: valid rules.
[[nodiscard]] std::array<std::uint8_t, ecs::kTerrainLayerCount>
terrain_rule_weights(const ecs::TerrainRules& rules, float slope_degrees, float height_fraction);

// Refills every weight from the rules. Precondition: valid terrain settings and N * N heights.
void apply_terrain_rules(ecs::Terrain& terrain);

// Chunks per side, (N - 1) / kTerrainChunkQuads.
[[nodiscard]] std::uint32_t terrain_chunks_per_side(const ecs::Terrain& terrain) noexcept;

// One chunk at one LOD level, in the terrain's local space: (kTerrainChunkQuads >> lod) + 1
// vertices per side, row-major by z. `positions` is the 12 B stream 0, `attributes` the 36 B
// stream 1 (normal, uv over the whole terrain in [0, 1], tangent along +x with w = -1 so the
// bitangent points to +z), `morph_heights` the height each vertex takes on the next coarser level
// (its own height on the coarsest), so a vertex morphed fully lies on the coarser level's surface
// and neighbouring levels meet without cracks. Triangles are counter-clockwise seen from above,
// each quad split along its (x0, z0)-(x1, z1) diagonal. Bounds cover both heights.
struct TerrainChunkMesh {
    std::vector<float> positions;     // 3 per vertex
    std::vector<float> attributes;    // kTerrainAttributeFloats per vertex
    std::vector<float> morph_heights; // 1 per vertex
    std::vector<std::uint32_t> indices;
    core::Vec3 bounds_min{0.0F};
    core::Vec3 bounds_max{0.0F};
};

// Preconditions: valid terrain, chunk_x and chunk_z < terrain_chunks_per_side, lod <
// kTerrainLodCount.
[[nodiscard]] TerrainChunkMesh build_terrain_chunk(const ecs::Terrain& terrain,
                                                   std::uint32_t chunk_x, std::uint32_t chunk_z,
                                                   std::uint32_t lod);

// Sidecar data files (ADR-0035 section 5): heights as raw little-endian uint16 (`.r16`), weights as
// raw RGBA8 (`.splat`), N from the scene's Terrain entry. Writing needs a valid terrain.
// Scene::load reads the bytes back into the in-memory JSON form (ecs::to_json(Terrain)), whose
// parse checks their sizes.
[[nodiscard]] std::expected<void, std::string>
write_terrain_data(const ecs::Terrain& terrain, const std::filesystem::path& heights_path,
                   const std::filesystem::path& weights_path);

// The terrain a scene draws and collides with (ADR-0035 section 1: one per scene in M34): the first
// entity with a Terrain in the registry's iteration order; `ignored` counts the others, which the
// caller refuses with a diagnostic.
struct TerrainChoice {
    ecs::Entity entity = ecs::kNullEntity;
    bool found = false;
    std::size_t ignored = 0;
};
[[nodiscard]] TerrainChoice choose_terrain(ecs::Registry& registry);

// The terrain that collides in Play (ADR-0035 section 3, 0037:T001a): choose_terrain's entity when
// it is a root (no parent) with a Transform whose position is finite and valid data
// (validate_terrain); otherwise none, and never another terrain in its place. Its height field
// starts at terrain_origin. The one copy of the rule: the simulation's PhysicsSync builds the body
// from it and the editor counts it as a Play body.
[[nodiscard]] std::optional<ecs::Entity> colliding_terrain(ecs::Registry& registry);

// The world position of sample (0, 0) at height 0 for a terrain centred on `translation`
// (ecs::Terrain).
[[nodiscard]] core::Vec3 terrain_origin(const ecs::Terrain& terrain,
                                        core::Vec3 translation) noexcept;

} // namespace aurore::scene
