#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/world/terrain.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace aurore::procedural {
namespace {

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

} // namespace

std::vector<std::uint16_t> generate_terrain_heights(std::uint32_t sample_count, float spacing,
                                                    const world::TerrainGenerator& generator) {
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
            field[(static_cast<std::size_t>(z) * sample_count) + x] = sum;
        }
    }
    const auto [low, high] = std::ranges::minmax(field);
    std::vector<std::uint16_t> heights(count, 0);
    const double range = high - low;
    if (range > 1e-12) {
        for (std::size_t i = 0; i < count; ++i) {
            const double t = (field[i] - low) / range;
            heights[i] = static_cast<std::uint16_t>(
                std::lround(t * std::numeric_limits<std::uint16_t>::max()));
        }
    }
    return heights;
}

world::Terrain make_generated_terrain(world::Terrain settings) {
    settings.heights =
        generate_terrain_heights(settings.sample_count, settings.spacing, settings.generator);
    apply_terrain_rules(settings);
    return settings;
}

} // namespace aurore::procedural
