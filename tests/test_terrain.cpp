// 0037:T001 (ADR-0035 sections 1, 2, 4 and 5): the terrain component's data logic - validation,
// the fBm generator, height-image import (16-bit PNG and .r16), normals, the slope/height rules,
// the chunk meshes with their continuous-LOD morph heights, the in-memory JSON form, the sidecar
// files of Scene::save/load, the version 3 to 4 migration and the one-terrain choice.
#include <aurore/assets/height_image.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/scene_io/component_serialization.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_io/scene_migration.hpp>
#include <aurore/scene_io/sidecars.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <numeric>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using aurore::core::AssetId;
using aurore::core::HeightImage;
using aurore::world::Terrain;
using aurore::world::Transform;
using Catch::Approx;
namespace scene_io = aurore::scene_io;
namespace procedural = aurore::procedural;
namespace world = aurore::world;
namespace assets = aurore::assets;
namespace ecs = aurore::ecs;
namespace core = aurore::core;

namespace {

Terrain small_settings(std::uint32_t samples = 129) {
    Terrain terrain{};
    terrain.sample_count = samples;
    terrain.spacing = 2.0F;
    terrain.height_scale = 50.0F;
    return terrain;
}

Terrain generated(std::uint32_t samples = 129, std::uint32_t seed = 7) {
    Terrain settings = small_settings(samples);
    settings.generator.seed = seed;
    settings.generator.wavelength_meters = 64.0F;
    return procedural::make_generated_terrain(settings);
}

// A terrain whose height is the plane h = a * x_local + b * z_local + c (in meters), as exactly as
// 16 bits allow.
Terrain planar(float a, float b, std::uint32_t samples = 65) {
    Terrain terrain = small_settings(samples);
    terrain.height_scale = 400.0F;
    const float half = world::terrain_extent(terrain) * 0.5F;
    terrain.heights.resize(static_cast<std::size_t>(samples) * samples);
    for (std::uint32_t z = 0; z < samples; ++z) {
        for (std::uint32_t x = 0; x < samples; ++x) {
            const float px = (static_cast<float>(x) * terrain.spacing) - half;
            const float pz = (static_cast<float>(z) * terrain.spacing) - half;
            const float meters = (a * px) + (b * pz) + 200.0F;
            terrain.heights[(static_cast<std::size_t>(z) * samples) + x] =
                static_cast<std::uint16_t>(std::lround(meters / 400.0F * 65535.0F));
        }
    }
    world::apply_terrain_rules(terrain);
    return terrain;
}

std::filesystem::path temp_dir(const std::string& name) {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / ("aurore_terrain_test_" + name);
    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);
    return path;
}

std::vector<char> read_bytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

nlohmann::json read_json(const std::filesystem::path& path) {
    std::ifstream file(path);
    return nlohmann::json::parse(file);
}

// --- A minimal PNG encoder (stored deflate blocks), enough to feed stb's 16-bit loader. ---

std::uint32_t crc32(std::span<const std::uint8_t> bytes) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const std::uint8_t byte : bytes) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1U) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

void put_be32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        out.push_back(static_cast<std::uint8_t>(value >> static_cast<unsigned>(shift)));
    }
}

void put_chunk(std::vector<std::uint8_t>& png, const char* type,
               const std::vector<std::uint8_t>& data) {
    put_be32(png, static_cast<std::uint32_t>(data.size()));
    std::vector<std::uint8_t> typed(type, type + 4);
    typed.insert(typed.end(), data.begin(), data.end());
    png.insert(png.end(), typed.begin(), typed.end());
    put_be32(png, crc32(typed));
}

// `channels` 1 (grey) or 2 (grey + alpha), 16 bits per channel; `samples` row-major, one value
// per pixel (the alpha is 0xFFFF).
std::vector<std::byte> encode_png16(std::uint32_t width, std::uint32_t height,
                                    const std::vector<std::uint16_t>& samples, int channels = 1) {
    std::vector<std::uint8_t> raw;
    for (std::uint32_t y = 0; y < height; ++y) {
        raw.push_back(0); // filter: none
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::uint16_t value = samples[(static_cast<std::size_t>(y) * width) + x];
            raw.push_back(static_cast<std::uint8_t>(value >> 8U));
            raw.push_back(static_cast<std::uint8_t>(value & 0xFFU));
            if (channels == 2) {
                raw.push_back(0xFF);
                raw.push_back(0xFF);
            }
        }
    }
    std::vector<std::uint8_t> zlib = {0x78, 0x01};
    std::size_t offset = 0;
    do {
        const std::size_t length = std::min<std::size_t>(65535, raw.size() - offset);
        const bool last = offset + length == raw.size();
        zlib.push_back(last ? 1 : 0);
        zlib.push_back(static_cast<std::uint8_t>(length & 0xFFU));
        zlib.push_back(static_cast<std::uint8_t>(length >> 8U));
        zlib.push_back(static_cast<std::uint8_t>(~length & 0xFFU));
        zlib.push_back(static_cast<std::uint8_t>((~length >> 8U) & 0xFFU));
        zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset),
                    raw.begin() + static_cast<std::ptrdiff_t>(offset + length));
        offset += length;
    } while (offset < raw.size());
    std::uint32_t s1 = 1;
    std::uint32_t s2 = 0;
    for (const std::uint8_t byte : raw) {
        s1 = (s1 + byte) % 65521U;
        s2 = (s2 + s1) % 65521U;
    }
    put_be32(zlib, (s2 << 16U) | s1);

    std::vector<std::uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<std::uint8_t> header;
    put_be32(header, width);
    put_be32(header, height);
    header.insert(header.end(), {16, static_cast<std::uint8_t>(channels == 2 ? 4 : 0), 0, 0, 0});
    put_chunk(png, "IHDR", header);
    put_chunk(png, "IDAT", zlib);
    put_chunk(png, "IEND", {});
    std::vector<std::byte> bytes(png.size());
    std::ranges::transform(png, bytes.begin(), [](std::uint8_t b) { return std::byte{b}; });
    return bytes;
}

std::vector<std::byte> encode_r16(const std::vector<std::uint16_t>& samples) {
    std::vector<std::byte> bytes;
    for (const std::uint16_t value : samples) {
        bytes.push_back(std::byte{static_cast<std::uint8_t>(value & 0xFFU)});
        bytes.push_back(std::byte{static_cast<std::uint8_t>(value >> 8U)});
    }
    return bytes;
}

std::vector<std::uint16_t> ramp_samples(std::uint32_t side) {
    std::vector<std::uint16_t> samples(static_cast<std::size_t>(side) * side);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        samples[i] = static_cast<std::uint16_t>((i * 977U) % 65536U);
    }
    return samples;
}

// The height of a chunk's mesh surface at local (x, z), from its positions: the quad's triangle
// split along its (x0, z0)-(x1, z1) diagonal, interpolated linearly.
float mesh_height_at(const world::TerrainChunkMesh& mesh, std::uint32_t side, float x, float z) {
    const float x0 = mesh.positions[0];
    const float z0 = mesh.positions[2];
    const float step = mesh.positions[3] - x0;
    const float gx = (x - x0) / step;
    const float gz = (z - z0) / step;
    const auto i = std::min(static_cast<std::uint32_t>(std::floor(gx)), side - 2);
    const auto j = std::min(static_cast<std::uint32_t>(std::floor(gz)), side - 2);
    const float fx = gx - static_cast<float>(i);
    const float fz = gz - static_cast<float>(j);
    const auto h = [&](std::uint32_t ii, std::uint32_t jj) {
        return mesh.positions[(((static_cast<std::size_t>(jj) * side) + ii) * 3) + 1];
    };
    const float h00 = h(i, j);
    const float h10 = h(i + 1, j);
    const float h01 = h(i, j + 1);
    const float h11 = h(i + 1, j + 1);
    if (fx >= fz) { // triangle (00, 11, 10)
        return h00 + (fx * (h10 - h00)) + (fz * (h11 - h10));
    }
    return h00 + (fz * (h01 - h00)) + (fx * (h11 - h01)); // triangle (00, 01, 11)
}

} // namespace

TEST_CASE("terrain sample counts are 2^k + 1 between 65 and 2049", "[terrain]") {
    for (const std::uint32_t valid : {65U, 129U, 257U, 513U, 1025U, 2049U}) {
        CAPTURE(valid);
        CHECK(world::valid_terrain_sample_count(valid));
    }
    for (const std::uint32_t invalid : {0U, 1U, 2U, 33U, 64U, 66U, 100U, 513U + 64U, 4097U}) {
        CAPTURE(invalid);
        CHECK_FALSE(world::valid_terrain_sample_count(invalid));
    }
}

TEST_CASE("terrain settings validation names the first unusable value", "[terrain]") {
    CHECK(world::validate_terrain_settings(Terrain{}));
    const auto refused = [](auto mutate) {
        Terrain terrain{};
        mutate(terrain);
        const auto result = world::validate_terrain_settings(terrain);
        CHECK_FALSE(result);
        if (!result) {
            CHECK_FALSE(result.error().empty());
        }
    };
    refused([](Terrain& t) { t.sample_count = 100; });
    refused([](Terrain& t) { t.spacing = 0.0F; });
    refused([](Terrain& t) { t.spacing = std::nanf(""); });
    refused([](Terrain& t) { t.height_scale = 0.0F; });
    refused([](Terrain& t) { t.height_scale = -1.0F; });
    refused([](Terrain& t) { t.layers[2].tiling_meters = 0.0F; });
    refused([](Terrain& t) { t.layers[1].blend_contrast = 1.5F; });
    refused([](Terrain& t) { t.rules.rock_slope_min_degrees = t.rules.rock_slope_max_degrees; });
    refused([](Terrain& t) { t.rules.grass_slope_max_degrees = 95.0F; });
    refused([](Terrain& t) { t.rules.grass_height_min = 0.9F; });
    refused([](Terrain& t) { t.generator.octaves = 0; });
    refused([](Terrain& t) { t.generator.octaves = 13; });
    refused([](Terrain& t) { t.generator.persistence = 1.0F; });
    refused([](Terrain& t) { t.generator.lacunarity = 1.0F; });
    refused([](Terrain& t) { t.generator.wavelength_meters = 0.5F; });

    // validate_terrain also checks the data sizes.
    CHECK_FALSE(world::validate_terrain(Terrain{}));
    Terrain terrain = generated(65);
    CHECK(world::validate_terrain(terrain));
    terrain.weights.pop_back();
    CHECK_FALSE(world::validate_terrain(terrain));
}

TEST_CASE("the generator is deterministic per seed and spans the full 16-bit range", "[terrain]") {
    const Terrain a = generated(129, 7);
    const Terrain b = generated(129, 7);
    const Terrain c = generated(129, 8);
    REQUIRE(a.heights.size() == 129U * 129U);
    CHECK(a.heights == b.heights);
    CHECK(a.weights == b.weights);
    CHECK(a.heights != c.heights);
    const auto [low, high] = std::ranges::minmax(a.heights);
    CHECK(low == 0);
    CHECK(high == 65535);
    // Relief: not a two-level field.
    std::vector<std::uint16_t> sorted = a.heights;
    std::ranges::sort(sorted);
    CHECK(std::ranges::unique(sorted).begin() - sorted.begin() > 1000);
}

TEST_CASE("normals follow the slope of a planar height field", "[terrain]") {
    const Terrain terrain = planar(0.5F, -0.25F);
    const core::Vec3 expected = glm::normalize(core::Vec3{-0.5F, 1.0F, 0.25F});
    for (const auto& [x, z] :
         {std::pair{0U, 0U}, std::pair{32U, 32U}, std::pair{64U, 10U}, std::pair{5U, 64U}}) {
        CAPTURE(x, z);
        const core::Vec3 normal = world::terrain_sample_normal(terrain, x, z);
        // 16-bit heights over 400 m are 6 mm steps: a one-sided border difference over 2 m is
        // within a few thousandths.
        CHECK(normal.x == Approx(expected.x).margin(5e-3));
        CHECK(normal.y == Approx(expected.y).margin(5e-3));
        CHECK(normal.z == Approx(expected.z).margin(5e-3));
    }
    // Positions are centred on the entity.
    const core::Vec3 corner = world::terrain_sample_position(terrain, 0, 0);
    CHECK(corner.x == Approx(-64.0F));
    CHECK(corner.z == Approx(-64.0F));
    const core::Vec3 centre = world::terrain_sample_position(terrain, 32, 32);
    CHECK(centre.x == Approx(0.0F));
    CHECK(centre.y == Approx(200.0F).margin(0.01));
}

TEST_CASE("the rules give rock on steep slopes, grass low and gentle, dirt high", "[terrain]") {
    const world::TerrainRules rules{};
    const auto sum = [](const auto& w) { return std::accumulate(w.begin(), w.end(), 0); };
    const auto flat_low = world::terrain_rule_weights(rules, 0.0F, 0.1F);
    CHECK(flat_low[world::kTerrainGrassLayer] == 255);
    const auto steep = world::terrain_rule_weights(rules, 60.0F, 0.1F);
    CHECK(steep[world::kTerrainRockLayer] == 255);
    const auto flat_high = world::terrain_rule_weights(rules, 0.0F, 0.95F);
    CHECK(flat_high[world::kTerrainDirtLayer] == 255);
    const auto moderate = world::terrain_rule_weights(rules, 20.0F, 0.1F); // grass fading to dirt
    CHECK(moderate[world::kTerrainGrassLayer] > 0);
    CHECK(moderate[world::kTerrainDirtLayer] > 0);
    CHECK(moderate[3] == 0);
    for (int slope_step = 0; slope_step <= 25; ++slope_step) {
        for (int height_step = 0; height_step <= 14; ++height_step) {
            const float slope = static_cast<float>(slope_step) * 3.6F;
            const float height = static_cast<float>(height_step) / 14.0F;
            CAPTURE(slope, height);
            CHECK(sum(world::terrain_rule_weights(rules, slope, height)) == 255);
        }
    }

    // A planar 45 degree slope is rock everywhere; a flat low field is grass.
    const Terrain cliff = planar(1.0F, 0.0F);
    for (std::size_t i = 0; i < cliff.weights.size(); i += 4) {
        CHECK(cliff.weights[i + world::kTerrainRockLayer] == 255);
    }
    const Terrain terrain = generated(65);
    for (std::size_t i = 0; i < terrain.weights.size(); i += 4) {
        CHECK(terrain.weights[i] + terrain.weights[i + 1] + terrain.weights[i + 2] +
                  terrain.weights[i + 3] ==
              255);
    }
}

TEST_CASE("height images decode from 16-bit PNG and .r16 and refuse bad input", "[terrain]") {
    const std::vector<std::uint16_t> samples = ramp_samples(65);
    const auto png = assets::decode_png_height_image(encode_png16(65, 65, samples));
    REQUIRE(png);
    CHECK(png->width == 65);
    CHECK(png->height == 65);
    CHECK(png->samples == samples);
    // A grey + alpha image keeps the grey channel.
    const auto grey_alpha = assets::decode_png_height_image(encode_png16(65, 65, samples, 2));
    REQUIRE(grey_alpha);
    CHECK(grey_alpha->samples == samples);

    const auto r16 = assets::decode_r16_height_image(encode_r16(samples));
    REQUIRE(r16);
    CHECK(r16->width == 65);
    CHECK(r16->samples == samples);

    CHECK_FALSE(assets::decode_png_height_image({}));
    const std::vector<std::byte> garbage(64, std::byte{0x42});
    CHECK_FALSE(assets::decode_png_height_image(garbage));
    CHECK_FALSE(assets::decode_r16_height_image({}));
    CHECK_FALSE(assets::decode_r16_height_image(std::vector<std::byte>(3)));
    CHECK_FALSE(assets::decode_r16_height_image(std::vector<std::byte>(2 * 10))); // not square

    const std::filesystem::path dir = temp_dir("images");
    {
        std::ofstream file(dir / "h.r16", std::ios::binary);
        const auto bytes = encode_r16(samples);
        file.write(reinterpret_cast<const char*>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
    }
    {
        std::ofstream file(dir / "h.PNG", std::ios::binary);
        const auto bytes = encode_png16(65, 65, samples);
        file.write(reinterpret_cast<const char*>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
    }
    const auto loaded_r16 = assets::load_height_image(dir / "h.r16");
    REQUIRE(loaded_r16);
    CHECK(loaded_r16->samples == samples);
    const auto loaded_png = assets::load_height_image(dir / "h.PNG");
    REQUIRE(loaded_png);
    CHECK(loaded_png->samples == samples);
    CHECK_FALSE(assets::load_height_image(dir / "h.tga"));
    CHECK_FALSE(assets::load_height_image(dir / "missing.r16"));
    std::filesystem::remove_all(dir);
}

TEST_CASE("an imported height image becomes a terrain of its size", "[terrain]") {
    const HeightImage image{.width = 129, .height = 129, .samples = ramp_samples(129)};
    const auto terrain = world::make_imported_terrain(small_settings(65), image);
    REQUIRE(terrain);
    CHECK(terrain->sample_count == 129);
    CHECK(terrain->heights == image.samples);
    CHECK(world::validate_terrain(*terrain));

    CHECK_FALSE(world::make_imported_terrain(
        small_settings(), HeightImage{.width = 129,
                                      .height = 65,
                                      .samples = std::vector<std::uint16_t>(129U * 65U)}));
    CHECK_FALSE(world::make_imported_terrain(
        small_settings(), HeightImage{.width = 100,
                                      .height = 100,
                                      .samples = std::vector<std::uint16_t>(100U * 100U)}));
    Terrain bad_settings = small_settings();
    bad_settings.spacing = -1.0F;
    CHECK_FALSE(world::make_imported_terrain(bad_settings, image));
}

TEST_CASE("chunk meshes have the documented sizes, face up and match their neighbours",
          "[terrain]") {
    const Terrain terrain = generated(129);
    REQUIRE(world::terrain_chunks_per_side(terrain) == 2);
    for (std::uint32_t lod = 0; lod < world::kTerrainLodCount; ++lod) {
        CAPTURE(lod);
        const std::uint32_t side = (world::kTerrainChunkQuads >> lod) + 1;
        const std::size_t vertices = static_cast<std::size_t>(side) * side;
        const world::TerrainChunkMesh a = world::build_terrain_chunk(terrain, 0, 0, lod);
        const world::TerrainChunkMesh b = world::build_terrain_chunk(terrain, 1, 0, lod);
        const world::TerrainChunkMesh c = world::build_terrain_chunk(terrain, 0, 1, lod);
        REQUIRE(a.positions.size() == vertices * 3);
        REQUIRE(a.attributes.size() == vertices * world::kTerrainAttributeFloats);
        REQUIRE(a.morph_heights.size() == vertices);
        REQUIRE(a.indices.size() == static_cast<std::size_t>(side - 1) * (side - 1) * 6);

        // Every triangle faces up (counter-clockwise seen from +y).
        for (std::size_t t = 0; t < a.indices.size(); t += 3) {
            const auto p = [&](std::uint32_t index) {
                return core::Vec3{a.positions[index * 3], a.positions[(index * 3) + 1],
                                  a.positions[(index * 3) + 2]};
            };
            const core::Vec3 p0 = p(a.indices[t]);
            const core::Vec3 n = glm::cross(p(a.indices[t + 1]) - p0, p(a.indices[t + 2]) - p0);
            REQUIRE(n.y > 0.0F);
        }
        // Bounds contain every vertex.
        for (std::size_t v = 0; v < vertices; ++v) {
            for (int axis = 0; axis < 3; ++axis) {
                REQUIRE(a.positions[(v * 3) + static_cast<std::size_t>(axis)] >=
                        a.bounds_min[axis]);
                REQUIRE(a.positions[(v * 3) + static_cast<std::size_t>(axis)] <=
                        a.bounds_max[axis]);
            }
        }
        // Shared edges: a's last column is b's first, a's last row is c's first, with the same
        // morph heights, so neighbours at one level never crack.
        for (std::uint32_t k = 0; k < side; ++k) {
            const std::size_t a_right = (static_cast<std::size_t>(k) * side) + (side - 1);
            const std::size_t b_left = static_cast<std::size_t>(k) * side;
            const std::size_t a_bottom = (static_cast<std::size_t>(side - 1) * side) + k;
            const std::size_t c_top = k;
            for (int axis = 0; axis < 3; ++axis) {
                const auto ax = static_cast<std::size_t>(axis);
                REQUIRE(a.positions[(a_right * 3) + ax] == b.positions[(b_left * 3) + ax]);
                REQUIRE(a.positions[(a_bottom * 3) + ax] == c.positions[(c_top * 3) + ax]);
            }
            REQUIRE(a.morph_heights[a_right] == b.morph_heights[b_left]);
            REQUIRE(a.morph_heights[a_bottom] == c.morph_heights[c_top]);
        }
        // uv spans the whole terrain: chunk (1, 0)'s last vertex of its first row is u = 1.
        CHECK(b.attributes[((side - 1) * world::kTerrainAttributeFloats) + 3] == Approx(1.0F));
        CHECK(a.attributes[3] == Approx(0.0F));
    }
}

TEST_CASE("a fully morphed level lies on the next coarser level's surface", "[terrain]") {
    const Terrain terrain = generated(129, 3);
    for (std::uint32_t lod = 0; lod + 1 < world::kTerrainLodCount; ++lod) {
        CAPTURE(lod);
        const std::uint32_t coarse_side = (world::kTerrainChunkQuads >> (lod + 1)) + 1;
        for (const auto& [cx, cz] : {std::pair{0U, 0U}, std::pair{1U, 1U}}) {
            const world::TerrainChunkMesh fine = world::build_terrain_chunk(terrain, cx, cz, lod);
            const world::TerrainChunkMesh coarse =
                world::build_terrain_chunk(terrain, cx, cz, lod + 1);
            for (std::size_t v = 0; v < fine.morph_heights.size(); ++v) {
                const float expected = mesh_height_at(coarse, coarse_side, fine.positions[v * 3],
                                                      fine.positions[(v * 3) + 2]);
                REQUIRE(fine.morph_heights[v] == Approx(expected).margin(1e-3));
            }
        }
    }
    // The coarsest level morphs to itself.
    const world::TerrainChunkMesh coarsest =
        world::build_terrain_chunk(terrain, 0, 0, world::kTerrainLodCount - 1);
    for (std::size_t v = 0; v < coarsest.morph_heights.size(); ++v) {
        REQUIRE(coarsest.morph_heights[v] == coarsest.positions[(v * 3) + 1]);
    }
}

TEST_CASE("the Terrain JSON form round-trips and refuses unusable entries", "[terrain][scene]") {
    Terrain original = generated(65);
    original.layers[0].base_color = AssetId::generate();
    original.layers[2].normal = AssetId::generate();
    original.layers[2].triplanar = true;
    original.layers[1].tiling_meters = 3.25F;
    original.rules.grass_height_max = 0.7F;
    original.generator.octaves = 5;
    nlohmann::json j;
    world::to_json(j, original);
    CHECK(j.at("heights").is_binary());
    CHECK(j.at("weights").is_binary());
    CHECK_FALSE(j.at("layers").at(1).contains("base_color")); // null ids are not written
    const auto parsed = world::terrain_from_json(j);
    REQUIRE(parsed);
    CHECK(*parsed == original);

    const auto refused = [&](auto mutate) {
        nlohmann::json bad = j;
        mutate(bad);
        const auto result = world::terrain_from_json(bad);
        CHECK_FALSE(result);
    };
    CHECK_FALSE(world::terrain_from_json(nlohmann::json::array()));
    refused([](nlohmann::json& b) { b.erase("heights"); });
    refused([](nlohmann::json& b) { b["weights"] = "not binary"; });
    refused([](nlohmann::json& b) { b["sample_count"] = 129; }); // data of the wrong size
    refused([](nlohmann::json& b) { b["sample_count"] = 100; });
    refused([](nlohmann::json& b) { b["spacing"] = "wide"; });
    refused([](nlohmann::json& b) { b["layers"].erase(3); });
    refused([](nlohmann::json& b) { b["layers"][0]["normal"] = "not-a-uuid"; });
    refused([](nlohmann::json& b) { b["rules"] = 3; });
    refused([](nlohmann::json& b) { b["generator"]["octaves"] = -1; });
    refused([](nlohmann::json& b) { b["layers"][1]["triplanar"] = 1; });

    // Absent settings take the defaults; unknown keys are ignored.
    nlohmann::json minimal = {{"heights", j.at("heights")},
                              {"weights", j.at("weights")},
                              {"sample_count", 65},
                              {"future", true}};
    const auto defaults = world::terrain_from_json(minimal);
    REQUIRE(defaults);
    CHECK(defaults->spacing == Terrain{}.spacing);
    CHECK(defaults->layers == Terrain{}.layers);
}

TEST_CASE("Scene::save writes the terrain's sidecar files and load reads them back",
          "[terrain][scene]") {
    const std::filesystem::path dir = temp_dir("save");
    const std::filesystem::path path = dir / "valley.json";
    Terrain terrain = generated(65);
    terrain.layers[2].base_color = AssetId::generate();
    {
        scene_io::Scene scene;
        auto& registry = scene.registry();
        const ecs::Entity other = registry.create();
        registry.emplace<Transform>(other, Transform{.position = {1.0F, 2.0F, 3.0F}});
        const ecs::Entity ground = registry.create();
        registry.emplace<Transform>(ground, Transform{.position = {0.0F, -5.0F, 0.0F}});
        registry.emplace<Terrain>(ground, terrain);
        REQUIRE(scene.save(path));
    }
    const nlohmann::json root = read_json(path);
    CHECK(root.at("version") == aurore::scene_io::kSceneFileVersion);
    const nlohmann::json& entry = root.at("entities").at(1).at("components").at("Terrain");
    // The names are content-addressed (ADR-0042 Decision 5): "<stem>.terrain.<hash16>.<ext>".
    const auto bytes = scene_io::encode_terrain_data(terrain);
    REQUIRE(bytes);
    const std::string heights_name =
        scene_io::content_addressed_name("valley", "terrain", bytes->heights, ".r16");
    const std::string weights_name =
        scene_io::content_addressed_name("valley", "terrain", bytes->weights, ".splat");
    CHECK(heights_name.size() == std::string_view("valley.terrain.").size() + 16 + 4);
    CHECK(heights_name.starts_with("valley.terrain."));
    CHECK(entry.at("heights_file") == heights_name);
    CHECK(entry.at("weights_file") == weights_name);
    CHECK_FALSE(entry.contains("heights"));
    CHECK_FALSE(entry.contains("weights"));
    REQUIRE(std::filesystem::exists(dir / heights_name));
    CHECK(std::filesystem::file_size(dir / heights_name) == 65U * 65U * 2U);
    CHECK(std::filesystem::file_size(dir / weights_name) == 65U * 65U * 4U);
    // The .r16 is little-endian.
    const std::vector<char> raw = read_bytes(dir / heights_name);
    CHECK(static_cast<std::uint8_t>(raw[0]) == (terrain.heights[0] & 0xFFU));
    CHECK(static_cast<std::uint8_t>(raw[1]) == (terrain.heights[0] >> 8U));

    scene_io::Scene loaded;
    REQUIRE(loaded.load(path));
    std::vector<Terrain> found;
    for (auto [entity, t] : ecs::View<Terrain>(loaded.registry())) {
        (void)entity;
        found.push_back(t);
    }
    REQUIRE(found.size() == 1);
    CHECK(found[0] == terrain);

    // Saving again reproduces the same files under the same names.
    const std::vector<char> before = read_bytes(dir / weights_name);
    REQUIRE(loaded.save(path));
    CHECK(read_bytes(dir / weights_name) == before);
    CHECK(read_json(path) == root);
    std::filesystem::remove_all(dir);
}

TEST_CASE("a terrain whose sidecar files are missing, wrong or outside the folder is dropped",
          "[terrain][scene]") {
    const std::filesystem::path dir = temp_dir("bad");
    const std::filesystem::path path = dir / "scene.json";
    {
        scene_io::Scene scene;
        const ecs::Entity ground = scene.registry().create();
        scene.registry().emplace<Transform>(ground, Transform{.position = {4.0F, 0.0F, 0.0F}});
        scene.registry().emplace<Terrain>(ground, generated(65));
        REQUIRE(scene.save(path));
    }
    const nlohmann::json saved = read_json(path);
    const auto load_with = [&](auto mutate) {
        nlohmann::json document = saved;
        mutate(document);
        {
            std::ofstream file(path);
            file << document.dump(2);
        }
        scene_io::Scene loaded;
        REQUIRE(loaded.load(path));
        std::size_t transforms = 0;
        std::size_t terrains = 0;
        for (auto [entity, transform] : ecs::View<Transform>(loaded.registry())) {
            ++transforms;
            terrains += loaded.registry().has<Terrain>(entity) ? 1U : 0U;
            CHECK(transform.position.x == 4.0F); // the entity still loads
        }
        CHECK(transforms == 1);
        return terrains;
    };
    CHECK(load_with([](nlohmann::json&) {}) == 1);
    const auto terrain_key = [](nlohmann::json& d) -> nlohmann::json& {
        return d["entities"][0]["components"]["Terrain"];
    };
    CHECK(load_with([&](nlohmann::json& d) { terrain_key(d)["heights_file"] = "none.r16"; }) == 0);
    CHECK(load_with([&](nlohmann::json& d) { terrain_key(d).erase("weights_file"); }) == 0);
    const std::string heights_name =
        saved.at("entities").at(0).at("components").at("Terrain").at("heights_file");
    const std::string weights_name =
        saved.at("entities").at(0).at("components").at("Terrain").at("weights_file");
    CHECK(load_with([&](nlohmann::json& d) {
              terrain_key(d)["heights_file"] = "../" + heights_name;
          }) == 0);
    CHECK(load_with([&](nlohmann::json& d) { terrain_key(d)["sample_count"] = 129; }) == 0);
    // A truncated sidecar is refused too.
    std::filesystem::resize_file(dir / weights_name, 10);
    CHECK(load_with([](nlohmann::json&) {}) == 0);
    std::filesystem::remove_all(dir);
}

TEST_CASE("the version 3 to 4 migration only bumps the version and drops a stray Terrain",
          "[terrain][scene][migration]") {
    const nlohmann::json v3 = {
        {"version", 3},
        {"entities",
         {{{"id", 0},
           {"parent_ref", nullptr},
           {"components", {{"Transform", {{"position", {0, 0, 0}}}}, {"Terrain", {{"x", 1}}}}}}}},
        {"exposure", {{"ev100", 15.0}}},
    };
    nlohmann::json expected = v3;
    expected["version"] = 4;
    expected["entities"][0]["components"].erase("Terrain");
    CHECK(scene_io::migrate_scene_v3_to_v4(v3) == expected);
    // The remaining steps add the scene wind and persistent entity identities.
    CHECK(scene_io::migrate_scene_document(v3) ==
          scene_io::migrate_scene_v5_to_v6(scene_io::migrate_scene_v4_to_v5(expected)));
    CHECK_THROWS_AS(scene_io::migrate_scene_v3_to_v4(expected), std::invalid_argument);
    CHECK_THROWS_AS(scene_io::migrate_scene_v3_to_v4(nlohmann::json::object()),
                    std::invalid_argument);
}

TEST_CASE("one terrain per scene: the first is chosen and the others counted", "[terrain]") {
    ecs::Registry registry;
    CHECK_FALSE(world::choose_terrain(registry).found);
    const ecs::Entity first = registry.create();
    registry.emplace<Terrain>(first, Terrain{});
    const ecs::Entity second = registry.create();
    registry.emplace<Terrain>(second, Terrain{});
    const world::TerrainChoice choice = world::choose_terrain(registry);
    CHECK(choice.found);
    CHECK(choice.entity == first);
    CHECK(choice.ignored == 1);
}
