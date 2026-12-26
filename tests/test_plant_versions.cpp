// Simplified versions of a plant (0050:T001, ADR-0053). CPU only.

#include <aurore/assets/gltf_mesh_importer.hpp>
#include <aurore/assets/plant_versions.hpp>
#include <aurore/core/hash.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace {

namespace assets = aurore::assets;
using aurore::core::Vec3;

Vec3 position_of(const assets::MeshData& mesh, const std::uint32_t vertex) {
    const auto& p = mesh.positions[vertex];
    return {p[0], p[1], p[2]};
}

// Adds a slightly curved sheet of `cells` x `cells` x 2 triangles. `tag` marks its texture
// coordinates, so that a test finds which piece a triangle came from.
void add_sheet(assets::MeshData& mesh, const Vec3 corner, const glm::vec2 size, const int cells,
               const int tag) {
    const auto first = static_cast<std::uint32_t>(mesh.positions.size());
    const auto row = static_cast<std::uint32_t>(cells + 1);
    for (int z = 0; z <= cells; ++z) {
        for (int x = 0; x <= cells; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(cells);
            const float v = static_cast<float>(z) / static_cast<float>(cells);
            mesh.positions.push_back({corner.x + (u * size.x),
                                      corner.y + (0.05F * size.x * std::sin(u * 3.0F)),
                                      corner.z + (v * size.y)});
            mesh.attributes.push_back({.normal = {0.0F, 1.0F, 0.0F},
                                       .uv = {(u * 0.5F) + static_cast<float>(tag), v * 0.5F},
                                       .tangent = {1.0F, 0.0F, 0.0F, 1.0F}});
        }
    }
    for (std::uint32_t z = 0; z + 1 < row; ++z) {
        for (std::uint32_t x = 0; x + 1 < row; ++x) {
            const std::uint32_t a = first + (z * row) + x;
            for (const std::uint32_t index : {a, a + row, a + 1, a + 1, a + row, a + row + 1}) {
                mesh.indices.push_back(index);
            }
        }
    }
}

// Makes everything since `first_index` one sub-mesh with its bounds.
void close_part(assets::MeshData& mesh, const std::uint32_t first_index) {
    assets::MeshBounds bounds{.min = Vec3{1.0e9F}, .max = Vec3{-1.0e9F}, .valid = true};
    for (const std::uint32_t vertex : std::span{mesh.indices}.subspan(first_index)) {
        bounds.min = glm::min(bounds.min, position_of(mesh, vertex));
        bounds.max = glm::max(bounds.max, position_of(mesh, vertex));
    }
    mesh.sub_meshes.push_back(
        {.first_index = first_index,
         .index_count = static_cast<std::uint32_t>(mesh.indices.size()) - first_index,
         .bounds = bounds});
    mesh.bounds = bounds;
}

constexpr int kLeaves = 400;

// Leaves of 32 triangles on a grid with gaps.
void add_leaves(assets::MeshData& mesh) {
    for (int leaf = 0; leaf < kLeaves; ++leaf) {
        const int row = leaf / 20;
        add_sheet(mesh,
                  {static_cast<float>(leaf % 20) * 0.1F, static_cast<float>(leaf % 7) * 0.05F,
                   static_cast<float>(row) * 0.1F},
                  glm::vec2{0.05F}, 4, leaf);
    }
}

assets::MeshData leaves() {
    assets::MeshData mesh;
    add_leaves(mesh);
    close_part(mesh, 0);
    return mesh;
}

double area_of(const assets::MeshData& mesh, const std::uint32_t first, const std::uint32_t count) {
    double area = 0.0;
    for (std::uint32_t corner = first; corner < first + count; corner += 3) {
        const Vec3 a = position_of(mesh, mesh.indices[corner]);
        const Vec3 b = position_of(mesh, mesh.indices[corner + 1]);
        const Vec3 c = position_of(mesh, mesh.indices[corner + 2]);
        area += 0.5 * static_cast<double>(glm::length(glm::cross(b - a, c - a)));
    }
    return area;
}

std::set<int> tags_of(const assets::MeshData& mesh, const std::uint32_t first,
                      const std::uint32_t count) {
    std::set<int> tags;
    for (const std::uint32_t vertex : std::span{mesh.indices}.subspan(first, count)) {
        tags.insert(static_cast<int>(mesh.attributes[vertex].uv[0]));
    }
    return tags;
}

// What holds for the versions of any mesh.
void check_versions(const assets::MeshData& mesh, const std::size_t original_indices) {
    REQUIRE(mesh.attributes.size() == mesh.positions.size());
    std::size_t next_index = original_indices;
    const assets::MeshVersion* previous = nullptr;
    for (const assets::MeshVersion& version : mesh.versions) {
        REQUIRE(version.sub_mesh < mesh.sub_meshes.size());
        const assets::SubMesh& part = mesh.sub_meshes[version.sub_mesh];
        CHECK(version.first_index == next_index);
        next_index += version.index_count;
        CHECK(version.index_count % 3 == 0);
        CHECK(version.error > 0.0F);
        CHECK(std::isfinite(version.error));

        const bool same_part = previous != nullptr && previous->sub_mesh == version.sub_mesh;
        CHECK((previous == nullptr || previous->sub_mesh <= version.sub_mesh));
        CHECK(version.index_count < (same_part ? previous->index_count : part.index_count));
        CHECK((!same_part || version.error >= previous->error));
        CHECK(area_of(mesh, version.first_index, version.index_count) ==
              Catch::Approx(area_of(mesh, part.first_index, part.index_count)).epsilon(0.1));

        bool inside = true;
        for (const std::uint32_t vertex :
             std::span{mesh.indices}.subspan(version.first_index, version.index_count)) {
            REQUIRE(vertex < mesh.positions.size());
            const Vec3 p = position_of(mesh, vertex);
            inside = inside && glm::all(glm::lessThanEqual(part.bounds.min, p)) &&
                     glm::all(glm::lessThanEqual(p, part.bounds.max));
        }
        CHECK(inside);
        previous = &version;
    }
    CHECK(next_index == mesh.indices.size());
}

std::vector<std::uint32_t> bytes_of(const assets::PlantVersions& made) {
    std::vector<std::uint32_t> bytes = made.indices;
    for (const auto& position : made.positions) {
        for (const float value : position) {
            bytes.push_back(std::bit_cast<std::uint32_t>(value));
        }
    }
    for (const assets::MeshAttributeVertex& vertex : made.attributes) {
        for (const std::uint32_t word : std::bit_cast<std::array<std::uint32_t, 9>>(vertex)) {
            bytes.push_back(word);
        }
    }
    for (const assets::MeshVersion& version : made.versions) {
        bytes.insert(bytes.end(), {version.sub_mesh, version.first_index, version.index_count,
                                   std::bit_cast<std::uint32_t>(version.error)});
    }
    return bytes;
}

// One number for the versions of a mesh: the place and texture coordinates of each corner, and the
// errors. Not the vertex numbers: they follow the welding of the tangents, which differs by host.
std::uint64_t shape_of(const assets::MeshData& mesh) {
    std::vector<std::uint32_t> words;
    for (const assets::MeshVersion& version : mesh.versions) {
        words.insert(words.end(), {version.sub_mesh, version.first_index, version.index_count,
                                   std::bit_cast<std::uint32_t>(version.error)});
        for (const std::uint32_t vertex :
             std::span{mesh.indices}.subspan(version.first_index, version.index_count)) {
            const auto& p = mesh.positions[vertex];
            const auto& uv = mesh.attributes[vertex].uv;
            for (const float value : {p[0], p[1], p[2], uv[0], uv[1]}) {
                words.push_back(std::bit_cast<std::uint32_t>(value));
            }
        }
    }
    return aurore::core::hash_block(std::as_bytes(std::span{words}));
}

} // namespace

TEST_CASE("Leaves become fewer and larger, and keep their area", "[assets][plant_versions]") {
    assets::MeshData mesh = leaves();
    const assets::MeshData original = mesh;
    assets::add_plant_versions(mesh, assets::make_plant_versions(mesh));

    REQUIRE(mesh.versions.size() == 3);
    check_versions(mesh, original.indices.size());
    const std::uint32_t triangles = original.sub_meshes[0].index_count / 3;
    constexpr std::array kDivisors{4U, 16U, 64U};
    std::set<int> finer = tags_of(mesh, 0, original.sub_meshes[0].index_count);
    REQUIRE(finer.size() == kLeaves);
    for (std::size_t step = 0; step < mesh.versions.size(); ++step) {
        const assets::MeshVersion& version = mesh.versions[step];
        CHECK(version.index_count / 3 <= (triangles / kDivisors.at(step)) * 5 / 4);
        CHECK(version.index_count / 3 >= (triangles / kDivisors.at(step)) * 3 / 4);
        // A leaf that is gone does not come back in a coarser version.
        std::set<int> tags = tags_of(mesh, version.first_index, version.index_count);
        CHECK(std::ranges::includes(finer, tags));
        finer = std::move(tags);
    }
    CHECK(finer.size() < kLeaves / 2);

    // What the mesh had stays in place.
    CHECK(std::ranges::equal(original.indices,
                             std::span{mesh.indices}.first(original.indices.size())));
    CHECK(std::ranges::equal(original.positions,
                             std::span{mesh.positions}.first(original.positions.size())));
    CHECK(mesh.sub_meshes.size() == 1);
}

TEST_CASE("One surface keeps its own vertices", "[assets][plant_versions]") {
    assets::MeshData mesh;
    add_sheet(mesh, Vec3{0.0F}, glm::vec2{2.0F}, 40, 0);
    close_part(mesh, 0);
    const assets::PlantVersions made = assets::make_plant_versions(mesh);

    REQUIRE(made.versions.size() == 3);
    CHECK(made.positions.empty());
    CHECK(made.attributes.empty());
    const std::size_t indices = mesh.indices.size();
    assets::add_plant_versions(mesh, made);
    check_versions(mesh, indices);
}

TEST_CASE("A twig among leaves stays and keeps its size", "[assets][plant_versions]") {
    constexpr int kTwig = kLeaves;
    constexpr float kLength = 1.5F;
    assets::MeshData mesh;
    add_leaves(mesh);
    add_sheet(mesh, {0.2F, 0.1F, 0.2F}, {kLength, 0.02F}, 8, kTwig);
    close_part(mesh, 0);
    const std::size_t indices = mesh.indices.size();
    assets::add_plant_versions(mesh, assets::make_plant_versions(mesh));

    REQUIRE(!mesh.versions.empty());
    check_versions(mesh, indices);
    for (const assets::MeshVersion& version : mesh.versions) {
        float low = 1.0e9F;
        float high = -1.0e9F;
        for (const std::uint32_t vertex :
             std::span{mesh.indices}.subspan(version.first_index, version.index_count)) {
            if (static_cast<int>(mesh.attributes[vertex].uv[0]) == kTwig) {
                low = std::min(low, position_of(mesh, vertex).x);
                high = std::max(high, position_of(mesh, vertex).x);
            }
        }
        CHECK(high - low == Catch::Approx(kLength).epsilon(0.001));
    }
}

TEST_CASE("Each part has its own versions, and a small one has none", "[assets][plant_versions]") {
    assets::MeshData mesh;
    add_sheet(mesh, Vec3{0.0F}, glm::vec2{1.0F}, 5, 0); // 50 triangles
    close_part(mesh, 0);
    const auto second = static_cast<std::uint32_t>(mesh.indices.size());
    add_leaves(mesh);
    close_part(mesh, second);
    const std::size_t indices = mesh.indices.size();
    assets::add_plant_versions(mesh, assets::make_plant_versions(mesh));

    REQUIRE(mesh.versions.size() == 3);
    check_versions(mesh, indices);
    CHECK(std::ranges::all_of(
        mesh.versions, [](const assets::MeshVersion& version) { return version.sub_mesh == 1; }));
    CHECK(assets::make_plant_versions(assets::MeshData{}).versions.empty());
}

TEST_CASE("The same plant gives the same bytes", "[assets][plant_versions]") {
    const assets::MeshData mesh = leaves();
    CHECK(bytes_of(assets::make_plant_versions(mesh)) ==
          bytes_of(assets::make_plant_versions(mesh)));
}

TEST_CASE("The plants of the Sandbox get the same simplified versions on every host",
          "[assets][plant_versions]") {
    struct Plant {
        const char* file;
        std::uint64_t shape; // shape_of its versions; new values also need a new kAlgorithm
    };
    const std::filesystem::path plants =
        std::filesystem::path{AURORE_SANDBOX_DIR} / "Assets" / "Vegetation";
    for (const auto& [file, shape] :
         {Plant{.file = "fern_02/fern_02_1k.gltf", .shape = 0xBF7D48CD115E3D33ULL},
          Plant{.file = "shrub_01/shrub_01_1k.gltf", .shape = 0xE63D7527A08CD6C4ULL},
          Plant{.file = "fir_sapling/fir_sapling_1k.gltf", .shape = 0x005B8520E32C3250ULL}}) {
        CAPTURE(file);
        assets::MeshData mesh = assets::import_gltf_mesh(plants / file).mesh;
        const std::size_t indices = mesh.indices.size();
        assets::add_plant_versions(mesh, assets::make_plant_versions(mesh));
        CHECK(shape_of(mesh) == shape);
        check_versions(mesh, indices);
        // A part with enough triangles has a version of about a sixteenth.
        for (std::uint32_t part = 0; part < mesh.sub_meshes.size(); ++part) {
            const std::uint32_t full = mesh.sub_meshes[part].index_count;
            if (full / 3 > 600) {
                CHECK(std::ranges::any_of(mesh.versions, [&](const assets::MeshVersion& version) {
                    return version.sub_mesh == part && version.index_count <= full / 15;
                }));
            }
        }
    }
}
