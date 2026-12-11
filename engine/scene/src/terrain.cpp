#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/hierarchy_components.hpp>
#include <aurore/scene/terrain.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <limits>
#include <numbers>
#include <utility>

namespace aurore::scene {

namespace {

constexpr float kMaxSample = 65535.0F;

std::string out_of_range(const char* name, float value) {
    return std::string("\"") + name + "\" is out of range (" + std::to_string(value) + ")";
}

bool finite_in(float value, float low, float high) noexcept {
    return std::isfinite(value) && value >= low && value <= high;
}

std::expected<void, std::string> validate_range(const char* name, float min_value, float max_value,
                                                float low, float high) {
    if (!finite_in(min_value, low, high) || !finite_in(max_value, low, high) ||
        !(min_value < max_value)) {
        return std::unexpected(std::string("the ") + name + " range needs " + std::to_string(low) +
                               " <= min < max <= " + std::to_string(high));
    }
    return {};
}

// 32-bit integer finaliser (MurmurHash3 fmix32): a well-mixed hash of the lattice point.
std::uint32_t mix(std::uint32_t h) noexcept {
    h ^= h >> 16U;
    h *= 0x85EBCA6BU;
    h ^= h >> 13U;
    h *= 0xC2B2AE35U;
    h ^= h >> 16U;
    return h;
}

std::uint32_t lattice_hash(std::uint32_t seed, std::int64_t ix, std::int64_t iz) noexcept {
    const auto x = static_cast<std::uint32_t>(ix);
    const auto z = static_cast<std::uint32_t>(iz);
    return mix(seed ^ mix(x * 0x9E3779B1U ^ mix(z * 0x7FEB352DU)));
}

// Gradient of a lattice point: one of eight unit directions.
float gradient_dot(std::uint32_t hash, double dx, double dz) noexcept {
    constexpr double kDiagonal = std::numbers::sqrt2 / 2.0;
    switch (hash & 7U) {
    case 0:
        return static_cast<float>(dx);
    case 1:
        return static_cast<float>(-dx);
    case 2:
        return static_cast<float>(dz);
    case 3:
        return static_cast<float>(-dz);
    case 4:
        return static_cast<float>(kDiagonal * (dx + dz));
    case 5:
        return static_cast<float>(kDiagonal * (dx - dz));
    case 6:
        return static_cast<float>(kDiagonal * (-dx + dz));
    default:
        return static_cast<float>(kDiagonal * (-dx - dz));
    }
}

double fade(double t) noexcept {
    return t * t * t * ((t * ((t * 6.0) - 15.0)) + 10.0);
}

// 2D gradient (Perlin) noise in about [-1, 1].
double gradient_noise(std::uint32_t seed, double x, double z) noexcept {
    const double fx = std::floor(x);
    const double fz = std::floor(z);
    const auto ix = static_cast<std::int64_t>(fx);
    const auto iz = static_cast<std::int64_t>(fz);
    const double dx = x - fx;
    const double dz = z - fz;
    const double n00 = gradient_dot(lattice_hash(seed, ix, iz), dx, dz);
    const double n10 = gradient_dot(lattice_hash(seed, ix + 1, iz), dx - 1.0, dz);
    const double n01 = gradient_dot(lattice_hash(seed, ix, iz + 1), dx, dz - 1.0);
    const double n11 = gradient_dot(lattice_hash(seed, ix + 1, iz + 1), dx - 1.0, dz - 1.0);
    const double u = fade(dx);
    const double v = fade(dz);
    const double nx0 = n00 + (u * (n10 - n00));
    const double nx1 = n01 + (u * (n11 - n01));
    return (nx0 + (v * (nx1 - nx0))) * std::numbers::sqrt2;
}

float smooth_ramp(float value, float low, float high) noexcept {
    const float t = std::clamp((value - low) / (high - low), 0.0F, 1.0F);
    return t * t * (3.0F - (2.0F * t));
}

std::size_t sample_index(std::uint32_t sample_count, std::uint32_t x, std::uint32_t z) noexcept {
    return (static_cast<std::size_t>(z) * sample_count) + x;
}

std::expected<void, std::string> write_file(const std::filesystem::path& path, const char* data,
                                            std::size_t size) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file.is_open()) {
        return std::unexpected("cannot open " + path.string() + " for writing");
    }
    file.write(data, static_cast<std::streamsize>(size));
    if (!file.good()) {
        return std::unexpected("cannot write " + path.string());
    }
    return {};
}

} // namespace

bool valid_terrain_sample_count(std::uint32_t sample_count) noexcept {
    return sample_count >= kMinTerrainSampleCount && sample_count <= kMaxTerrainSampleCount &&
           std::has_single_bit(sample_count - 1);
}

std::expected<void, std::string> validate_terrain_settings(const ecs::Terrain& terrain) {
    if (!valid_terrain_sample_count(terrain.sample_count)) {
        return std::unexpected("\"sample_count\" " + std::to_string(terrain.sample_count) +
                               " is not 2^k + 1 in [" + std::to_string(kMinTerrainSampleCount) +
                               ", " + std::to_string(kMaxTerrainSampleCount) + "]");
    }
    if (!finite_in(terrain.spacing, kMinTerrainSpacing, kMaxTerrainSpacing)) {
        return std::unexpected(out_of_range("spacing", terrain.spacing));
    }
    if (!finite_in(terrain.height_scale, 0.0F, kMaxTerrainHeightScale) ||
        !(terrain.height_scale > 0.0F)) {
        return std::unexpected(out_of_range("height_scale", terrain.height_scale));
    }
    for (const ecs::TerrainLayer& layer : terrain.layers) {
        if (!finite_in(layer.tiling_meters, 0.01F, 1024.0F)) {
            return std::unexpected(out_of_range("tiling_meters", layer.tiling_meters));
        }
        if (!finite_in(layer.blend_contrast, 0.0F, 1.0F)) {
            return std::unexpected(out_of_range("blend_contrast", layer.blend_contrast));
        }
    }
    const ecs::TerrainRules& rules = terrain.rules;
    if (auto result = validate_range("rock slope", rules.rock_slope_min_degrees,
                                     rules.rock_slope_max_degrees, 0.0F, 90.0F);
        !result) {
        return result;
    }
    if (auto result = validate_range("grass slope", rules.grass_slope_min_degrees,
                                     rules.grass_slope_max_degrees, 0.0F, 90.0F);
        !result) {
        return result;
    }
    if (auto result = validate_range("grass height", rules.grass_height_min, rules.grass_height_max,
                                     0.0F, 1.0F);
        !result) {
        return result;
    }
    const ecs::TerrainGenerator& generator = terrain.generator;
    if (generator.octaves < 1 || generator.octaves > kMaxTerrainOctaves) {
        return std::unexpected("\"octaves\" " + std::to_string(generator.octaves) +
                               " is not in [1, " + std::to_string(kMaxTerrainOctaves) + "]");
    }
    if (!finite_in(generator.wavelength_meters, 1.0F, 65536.0F)) {
        return std::unexpected(out_of_range("wavelength_meters", generator.wavelength_meters));
    }
    if (!finite_in(generator.persistence, 0.0F, 1.0F) || !(generator.persistence > 0.0F) ||
        !(generator.persistence < 1.0F)) {
        return std::unexpected(out_of_range("persistence", generator.persistence));
    }
    if (!finite_in(generator.lacunarity, 1.0F, 4.0F) || !(generator.lacunarity > 1.0F)) {
        return std::unexpected(out_of_range("lacunarity", generator.lacunarity));
    }
    return {};
}

std::expected<void, std::string> validate_terrain(const ecs::Terrain& terrain) {
    if (auto result = validate_terrain_settings(terrain); !result) {
        return result;
    }
    const std::size_t samples =
        static_cast<std::size_t>(terrain.sample_count) * terrain.sample_count;
    if (terrain.heights.size() != samples) {
        return std::unexpected("the height data holds " + std::to_string(terrain.heights.size()) +
                               " samples instead of " + std::to_string(samples));
    }
    if (terrain.weights.size() != samples * ecs::kTerrainLayerCount) {
        return std::unexpected("the weight data holds " + std::to_string(terrain.weights.size()) +
                               " bytes instead of " +
                               std::to_string(samples * ecs::kTerrainLayerCount));
    }
    return {};
}

std::vector<std::uint16_t> generate_terrain_heights(std::uint32_t sample_count, float spacing,
                                                    const ecs::TerrainGenerator& generator) {
    const std::size_t count = static_cast<std::size_t>(sample_count) * sample_count;
    std::vector<double> field(count, 0.0);
    const double half = static_cast<double>(sample_count - 1) / 2.0;
    for (std::uint32_t z = 0; z < sample_count; ++z) {
        for (std::uint32_t x = 0; x < sample_count; ++x) {
            const double px = (static_cast<double>(x) - half) * spacing;
            const double pz = (static_cast<double>(z) - half) * spacing;
            double frequency = 1.0 / generator.wavelength_meters;
            double amplitude = 1.0;
            double sum = 0.0;
            for (std::uint32_t octave = 0; octave < generator.octaves; ++octave) {
                const std::uint32_t octave_seed = mix(generator.seed + (octave * 0x632BE5ABU));
                sum += amplitude * gradient_noise(octave_seed, px * frequency, pz * frequency);
                frequency *= generator.lacunarity;
                amplitude *= generator.persistence;
            }
            field[sample_index(sample_count, x, z)] = sum;
        }
    }
    const auto [low, high] = std::ranges::minmax(field);
    std::vector<std::uint16_t> heights(count, 0);
    const double range = high - low;
    if (range > 1e-12) {
        for (std::size_t i = 0; i < count; ++i) {
            const double t = (field[i] - low) / range;
            heights[i] = static_cast<std::uint16_t>(std::lround(t * kMaxSample));
        }
    }
    return heights;
}

ecs::Terrain make_generated_terrain(ecs::Terrain settings) {
    settings.heights =
        generate_terrain_heights(settings.sample_count, settings.spacing, settings.generator);
    apply_terrain_rules(settings);
    return settings;
}

std::expected<ecs::Terrain, std::string> make_imported_terrain(ecs::Terrain settings,
                                                               const assets::HeightImage& image) {
    if (image.width != image.height) {
        return std::unexpected("the height image is " + std::to_string(image.width) + " x " +
                               std::to_string(image.height) + "; a terrain needs a square image");
    }
    if (!valid_terrain_sample_count(image.width)) {
        return std::unexpected("the height image side " + std::to_string(image.width) +
                               " is not 2^k + 1 in [" + std::to_string(kMinTerrainSampleCount) +
                               ", " + std::to_string(kMaxTerrainSampleCount) +
                               "] (65, 129, 257, 513, 1025 or 2049)");
    }
    if (image.samples.size() != static_cast<std::size_t>(image.width) * image.height) {
        return std::unexpected(std::string("the height image's sample data has the wrong size"));
    }
    settings.sample_count = image.width;
    if (auto result = validate_terrain_settings(settings); !result) {
        return std::unexpected(result.error());
    }
    settings.heights = image.samples;
    apply_terrain_rules(settings);
    return settings;
}

float terrain_extent(const ecs::Terrain& terrain) noexcept {
    return static_cast<float>(terrain.sample_count - 1) * terrain.spacing;
}

float terrain_sample_height(const ecs::Terrain& terrain, std::uint32_t x,
                            std::uint32_t z) noexcept {
    return static_cast<float>(terrain.heights[sample_index(terrain.sample_count, x, z)]) /
           kMaxSample * terrain.height_scale;
}

core::Vec3 terrain_sample_position(const ecs::Terrain& terrain, std::uint32_t x,
                                   std::uint32_t z) noexcept {
    const float half = terrain_extent(terrain) * 0.5F;
    return {(static_cast<float>(x) * terrain.spacing) - half, terrain_sample_height(terrain, x, z),
            (static_cast<float>(z) * terrain.spacing) - half};
}

core::Vec3 terrain_sample_normal(const ecs::Terrain& terrain, std::uint32_t x,
                                 std::uint32_t z) noexcept {
    const std::uint32_t last = terrain.sample_count - 1;
    const std::uint32_t x0 = x > 0 ? x - 1 : x;
    const std::uint32_t x1 = x < last ? x + 1 : x;
    const std::uint32_t z0 = z > 0 ? z - 1 : z;
    const std::uint32_t z1 = z < last ? z + 1 : z;
    const float dhdx =
        (terrain_sample_height(terrain, x1, z) - terrain_sample_height(terrain, x0, z)) /
        (static_cast<float>(x1 - x0) * terrain.spacing);
    const float dhdz =
        (terrain_sample_height(terrain, x, z1) - terrain_sample_height(terrain, x, z0)) /
        (static_cast<float>(z1 - z0) * terrain.spacing);
    return glm::normalize(core::Vec3{-dhdx, 1.0F, -dhdz});
}

std::array<std::uint8_t, ecs::kTerrainLayerCount>
terrain_rule_weights(const ecs::TerrainRules& rules, float slope_degrees, float height_fraction) {
    const float rock =
        smooth_ramp(slope_degrees, rules.rock_slope_min_degrees, rules.rock_slope_max_degrees);
    const float grass_by_slope = 1.0F - smooth_ramp(slope_degrees, rules.grass_slope_min_degrees,
                                                    rules.grass_slope_max_degrees);
    const float grass_by_height =
        1.0F - smooth_ramp(height_fraction, rules.grass_height_min, rules.grass_height_max);
    const float grass = (1.0F - rock) * grass_by_slope * grass_by_height;
    const float dirt = std::max(0.0F, 1.0F - rock - grass);
    std::array<float, ecs::kTerrainLayerCount> wanted{};
    wanted[ecs::kTerrainDirtLayer] = dirt * 255.0F;
    wanted[ecs::kTerrainGrassLayer] = grass * 255.0F;
    wanted[ecs::kTerrainRockLayer] = rock * 255.0F;
    // Largest remainder: floor each share, then give the missing units to the largest fractions so
    // the bytes always sum to 255.
    std::array<std::uint8_t, ecs::kTerrainLayerCount> weights{};
    int total = 0;
    for (std::size_t i = 0; i < weights.size(); ++i) {
        weights[i] = static_cast<std::uint8_t>(std::floor(wanted[i]));
        total += weights[i];
    }
    while (total < 255) {
        std::size_t best = 0;
        float best_fraction = -1.0F;
        for (std::size_t i = 0; i < weights.size(); ++i) {
            const float fraction = wanted[i] - static_cast<float>(weights[i]);
            if (fraction > best_fraction) {
                best_fraction = fraction;
                best = i;
            }
        }
        ++weights[best];
        ++total;
    }
    return weights;
}

std::optional<TerrainSurfacePoint> terrain_surface_at(const ecs::Terrain& terrain, float local_x,
                                                      float local_z) noexcept {
    const std::size_t n = terrain.sample_count;
    const bool usable = n >= 2 && terrain.heights.size() == n * n &&
                        std::isfinite(terrain.spacing) && terrain.spacing > 0.0F &&
                        std::isfinite(terrain.height_scale) && terrain.height_scale > 0.0F;
    if (!usable || !std::isfinite(local_x) || !std::isfinite(local_z)) {
        return std::nullopt;
    }
    const float half = static_cast<float>(n - 1) * terrain.spacing * 0.5F;
    const float last = static_cast<float>(n - 1);
    const float sx = (local_x + half) / terrain.spacing;
    const float sz = (local_z + half) / terrain.spacing;
    if (sx < 0.0F || sz < 0.0F || sx > last || sz > last) {
        return std::nullopt;
    }
    const auto cells = static_cast<std::uint32_t>(n - 1);
    const std::uint32_t i = std::min(static_cast<std::uint32_t>(sx), cells - 1);
    const std::uint32_t j = std::min(static_cast<std::uint32_t>(sz), cells - 1);
    const float fx = sx - static_cast<float>(i);
    const float fz = sz - static_cast<float>(j);
    const auto at = [&](std::uint32_t x, std::uint32_t z) {
        return static_cast<float>(terrain.heights[(std::size_t{z} * n) + x]);
    };
    const float h00 = at(i, j);
    const float h10 = at(i + 1, j);
    const float h01 = at(i, j + 1);
    const float h11 = at(i + 1, j + 1);
    // The (x0, z0)-(x1, z1) diagonal splits the cell; each triangle is a plane.
    const bool lower = fx >= fz;
    const float h = lower ? h00 + (fx * (h10 - h00)) + (fz * (h11 - h10))
                          : h00 + (fz * (h01 - h00)) + (fx * (h11 - h01));
    const float to_meters = terrain.height_scale / kMaxSample;
    const float dx = (lower ? h10 - h00 : h11 - h01) * to_meters / terrain.spacing;
    const float dz = (lower ? h11 - h10 : h01 - h00) * to_meters / terrain.spacing;
    TerrainSurfacePoint point;
    point.height = h * to_meters;
    point.slope_degrees =
        std::atan(std::sqrt((dx * dx) + (dz * dz))) * 180.0F / std::numbers::pi_v<float>;
    if (terrain.weights.size() == n * n * ecs::kTerrainLayerCount) {
        const auto weight = [&](std::uint32_t x, std::uint32_t z, std::uint32_t layer) {
            return static_cast<float>(
                terrain.weights[(((std::size_t{z} * n) + x) * ecs::kTerrainLayerCount) + layer]);
        };
        for (std::uint32_t layer = 0; layer < ecs::kTerrainLayerCount; ++layer) {
            const float bottom =
                weight(i, j, layer) + (fx * (weight(i + 1, j, layer) - weight(i, j, layer)));
            const float top = weight(i, j + 1, layer) +
                              (fx * (weight(i + 1, j + 1, layer) - weight(i, j + 1, layer)));
            point.weights.at(layer) = (bottom + (fz * (top - bottom))) / 255.0F;
        }
    }
    return point;
}

std::optional<float> terrain_height_at(const ecs::Terrain& terrain, float local_x,
                                       float local_z) noexcept {
    const auto point = terrain_surface_at(terrain, local_x, local_z);
    if (!point) {
        return std::nullopt;
    }
    return point->height;
}

void apply_terrain_rules(ecs::Terrain& terrain) {
    const std::uint32_t n = terrain.sample_count;
    terrain.weights.assign(static_cast<std::size_t>(n) * n * ecs::kTerrainLayerCount, 0);
    for (std::uint32_t z = 0; z < n; ++z) {
        for (std::uint32_t x = 0; x < n; ++x) {
            const core::Vec3 normal = terrain_sample_normal(terrain, x, z);
            const float slope =
                std::acos(std::clamp(normal.y, -1.0F, 1.0F)) * 180.0F / std::numbers::pi_v<float>;
            const float fraction =
                static_cast<float>(terrain.heights[sample_index(n, x, z)]) / kMaxSample;
            const auto weights = terrain_rule_weights(terrain.rules, slope, fraction);
            std::ranges::copy(weights, terrain.weights.begin() +
                                           static_cast<std::ptrdiff_t>(sample_index(n, x, z) *
                                                                       ecs::kTerrainLayerCount));
        }
    }
}

std::uint32_t terrain_chunks_per_side(const ecs::Terrain& terrain) noexcept {
    return (terrain.sample_count - 1) / kTerrainChunkQuads;
}

TerrainChunkMesh build_terrain_chunk(const ecs::Terrain& terrain, std::uint32_t chunk_x,
                                     std::uint32_t chunk_z, std::uint32_t lod) {
    const std::uint32_t step = 1U << lod;
    const std::uint32_t quads = kTerrainChunkQuads >> lod;
    const std::uint32_t side = quads + 1;
    const std::uint32_t base_x = chunk_x * kTerrainChunkQuads;
    const std::uint32_t base_z = chunk_z * kTerrainChunkQuads;
    const bool coarsest = lod + 1 == kTerrainLodCount;
    const float uv_scale = 1.0F / static_cast<float>(terrain.sample_count - 1);

    TerrainChunkMesh mesh;
    const std::size_t vertex_count = static_cast<std::size_t>(side) * side;
    mesh.positions.reserve(vertex_count * 3);
    mesh.attributes.reserve(vertex_count * kTerrainAttributeFloats);
    mesh.morph_heights.reserve(vertex_count);
    mesh.bounds_min = core::Vec3{std::numeric_limits<float>::max()};
    mesh.bounds_max = core::Vec3{std::numeric_limits<float>::lowest()};

    const auto height = [&](std::uint32_t x, std::uint32_t z) {
        return terrain_sample_height(terrain, x, z);
    };
    for (std::uint32_t j = 0; j < side; ++j) {
        for (std::uint32_t i = 0; i < side; ++i) {
            const std::uint32_t x = base_x + (i * step);
            const std::uint32_t z = base_z + (j * step);
            const core::Vec3 position = terrain_sample_position(terrain, x, z);
            const core::Vec3 normal = terrain_sample_normal(terrain, x, z);
            // Tangent along +x, orthogonalized against the normal.
            const core::Vec3 tangent =
                glm::normalize(core::Vec3{1.0F, 0.0F, 0.0F} - (normal * normal.x));

            // The height this vertex takes on the next coarser level: an odd vertex lies on the
            // middle of a coarse edge or of a coarse diagonal (the same diagonal direction as
            // this level's quads), so it takes the mean of that segment's ends.
            float morph = position.y;
            if (!coarsest) {
                const bool odd_i = (i & 1U) != 0;
                const bool odd_j = (j & 1U) != 0;
                if (odd_i && odd_j) {
                    morph = 0.5F * (height(x - step, z - step) + height(x + step, z + step));
                } else if (odd_i) {
                    morph = 0.5F * (height(x - step, z) + height(x + step, z));
                } else if (odd_j) {
                    morph = 0.5F * (height(x, z - step) + height(x, z + step));
                }
            }

            mesh.positions.insert(mesh.positions.end(), {position.x, position.y, position.z});
            mesh.attributes.insert(mesh.attributes.end(),
                                   {normal.x, normal.y, normal.z, static_cast<float>(x) * uv_scale,
                                    static_cast<float>(z) * uv_scale, tangent.x, tangent.y,
                                    tangent.z, -1.0F});
            mesh.morph_heights.push_back(morph);
            const float low = std::min(position.y, morph);
            const float high = std::max(position.y, morph);
            mesh.bounds_min = glm::min(mesh.bounds_min, core::Vec3{position.x, low, position.z});
            mesh.bounds_max = glm::max(mesh.bounds_max, core::Vec3{position.x, high, position.z});
        }
    }

    mesh.indices.reserve(static_cast<std::size_t>(quads) * quads * 6);
    for (std::uint32_t j = 0; j < quads; ++j) {
        for (std::uint32_t i = 0; i < quads; ++i) {
            const std::uint32_t a = (j * side) + i; // (x0, z0)
            const std::uint32_t b = a + 1;          // (x1, z0)
            const std::uint32_t c = a + side;       // (x0, z1)
            const std::uint32_t d = c + 1;          // (x1, z1)
            mesh.indices.insert(mesh.indices.end(), {a, c, d, a, d, b});
        }
    }
    return mesh;
}

std::expected<void, std::string> write_terrain_data(const ecs::Terrain& terrain,
                                                    const std::filesystem::path& heights_path,
                                                    const std::filesystem::path& weights_path) {
    if (auto result = validate_terrain(terrain); !result) {
        return result;
    }
    std::vector<char> raw(terrain.heights.size() * 2);
    for (std::size_t i = 0; i < terrain.heights.size(); ++i) {
        raw[2 * i] = static_cast<char>(terrain.heights[i] & 0xFFU);
        raw[(2 * i) + 1] = static_cast<char>(terrain.heights[i] >> 8U);
    }
    if (auto result = write_file(heights_path, raw.data(), raw.size()); !result) {
        return result;
    }
    return write_file(weights_path, reinterpret_cast<const char*>(terrain.weights.data()),
                      terrain.weights.size());
}

TerrainChoice choose_terrain(ecs::Registry& registry) {
    TerrainChoice choice;
    for (auto [entity, terrain] : ecs::View<ecs::Terrain>(registry)) {
        (void)terrain;
        if (!choice.found) {
            choice.entity = entity;
            choice.found = true;
        } else {
            ++choice.ignored;
        }
    }
    return choice;
}

std::optional<ecs::Entity> colliding_terrain(ecs::Registry& registry) {
    const TerrainChoice choice = choose_terrain(registry);
    if (!choice.found || !registry.has<ecs::Transform>(choice.entity)) {
        return std::nullopt;
    }
    if (registry.has<Parent>(choice.entity) &&
        registry.get<Parent>(choice.entity).parent != ecs::kNullEntity) {
        return std::nullopt;
    }
    const core::Vec3 position = registry.get<ecs::Transform>(choice.entity).position;
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) ||
        !validate_terrain(registry.get<ecs::Terrain>(choice.entity))) {
        return std::nullopt;
    }
    return choice.entity;
}

core::Vec3 terrain_origin(const ecs::Terrain& terrain, core::Vec3 translation) noexcept {
    const float half = terrain_extent(terrain) * 0.5F;
    return translation - core::Vec3{half, 0.0F, half};
}

} // namespace aurore::scene
