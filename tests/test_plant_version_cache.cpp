// The cache file of a plant's simplified versions (0050:T002, ADR-0053 Decision 2).

#include <aurore/assets/plant_version_cache.hpp>
#include <aurore/core/fs.hpp>
#include <aurore/core/hash.hpp>

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <optional>
#include <thread>
#include <vector>

#include "project_test_support.hpp"

namespace {

namespace assets = aurore::assets;
using aurore::core::Vec3;
using aurore::test::TempDir;

constexpr std::uint64_t kKey = 0x0123456789ABCDEFULL;

assets::PlantVersions sample(const float x = 1.0F) {
    return {.positions = {{x, 2.0F, 3.0F}, {4.0F, 5.0F, 6.0F}},
            .attributes = {{.normal = {0.0F, 1.0F, 0.0F},
                            .uv = {0.25F, 0.5F},
                            .tangent = {1.0F, 0.0F, 0.0F, -1.0F}},
                           {.normal = {0.0F, 0.0F, 1.0F},
                            .uv = {0.75F, 1.0F},
                            .tangent = {0.0F, 1.0F, 0.0F, 1.0F}}},
            .indices = {9, 10, 0, 1, 2, 3},
            .versions = {{.sub_mesh = 0, .first_index = 30, .index_count = 6, .error = 0.5F}}};
}

template <typename T> bool same_bytes(const std::vector<T>& a, const std::vector<T>& b) {
    return a.size() == b.size() &&
           (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
}

bool same(const assets::PlantVersions& a, const assets::PlantVersions& b) {
    return same_bytes(a.positions, b.positions) && same_bytes(a.attributes, b.attributes) &&
           same_bytes(a.indices, b.indices) && same_bytes(a.versions, b.versions);
}

// The only file of the folder.
std::filesystem::path only_file(const std::filesystem::path& folder) {
    std::filesystem::directory_iterator it(folder);
    REQUIRE(it != std::filesystem::directory_iterator{});
    std::filesystem::path path = it->path();
    CHECK(std::next(it) == std::filesystem::directory_iterator{});
    return path;
}

} // namespace

TEST_CASE("The versions of a plant come back from the cache", "[assets][plant_versions]") {
    const TempDir dir{"aurore_plant_cache_"};
    const std::filesystem::path folder = dir.root / "not" / "yet";
    CHECK_FALSE(assets::load_plant_versions(folder, kKey));

    for (const assets::PlantVersions& made : {sample(), assets::PlantVersions{}}) {
        REQUIRE(assets::store_plant_versions(folder, kKey, made));
        const std::optional<assets::PlantVersions> loaded =
            assets::load_plant_versions(folder, kKey);
        REQUIRE(loaded);
        CHECK(same(*loaded, made));
    }
    CHECK(only_file(folder).filename() == "0123456789abcdef.plant");
    CHECK_FALSE(assets::load_plant_versions(folder, kKey + 1));
}

TEST_CASE("A cache file that is short, damaged or misplaced is not used",
          "[assets][plant_versions]") {
    const TempDir dir{"aurore_plant_cache_"};
    REQUIRE(assets::store_plant_versions(dir.root, kKey, sample()));
    const std::filesystem::path path = only_file(dir.root);
    const std::vector<std::uint8_t> whole = aurore::core::fs::read_file(path).value();

    const auto refused = [&](const std::vector<std::uint8_t>& bytes) {
        REQUIRE(aurore::core::fs::write_atomic(path, bytes));
        return !assets::load_plant_versions(dir.root, kKey).has_value();
    };
    bool all_refused = true;
    for (std::size_t size = 0; size < whole.size(); size += 7) {
        all_refused =
            all_refused && refused({whole.begin(), whole.begin() + static_cast<long>(size)});
    }
    for (std::size_t at = 0; at < whole.size(); at += 5) {
        std::vector<std::uint8_t> damaged = whole;
        damaged[at] ^= 0x40U;
        all_refused = all_refused && refused(damaged);
    }
    std::vector<std::uint8_t> longer = whole;
    longer.push_back(0);
    CHECK(refused(longer));
    CHECK(all_refused);
    CHECK_FALSE(refused(whole));

    // The file of one plant under the name of another.
    std::filesystem::rename(path, dir.root / (aurore::core::to_hex16(kKey + 1) + ".plant"));
    CHECK_FALSE(assets::load_plant_versions(dir.root, kKey + 1));

    // A folder that cannot exist is reported, and nothing else happens.
    REQUIRE(aurore::core::fs::write_atomic(dir.root / "file", whole));
    CHECK_FALSE(assets::store_plant_versions(dir.root / "file", kKey, sample()));
}

TEST_CASE("Two editors may keep the same plant at once", "[assets][plant_versions]") {
    const TempDir dir{"aurore_plant_cache_"};
    const std::array written{sample(1.0F), sample(2.0F)};
    std::atomic<int> writing{2};
    const auto write = [&](const assets::PlantVersions& made) {
        for (int i = 0; i < 20; ++i) {
            static_cast<void>(assets::store_plant_versions(dir.root, kKey, made));
        }
        --writing;
    };
    std::thread first([&] { write(written[0]); });
    std::thread second([&] { write(written[1]); });
    int torn = 0;
    while (writing != 0) {
        if (const auto loaded = assets::load_plant_versions(dir.root, kKey);
            loaded && !same(*loaded, written[0]) && !same(*loaded, written[1])) {
            ++torn;
        }
    }
    first.join();
    second.join();
    CHECK(torn == 0);
    CHECK(assets::load_plant_versions(dir.root, kKey));
    CHECK_FALSE(only_file(dir.root).empty()); // no temporary file stays
}

TEST_CASE("The key of a plant follows its content", "[assets][plant_versions]") {
    assets::MeshData mesh;
    mesh.positions = {{0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F}};
    mesh.attributes.resize(3);
    mesh.indices = {0, 1, 2};
    mesh.sub_meshes = {{.first_index = 0,
                        .index_count = 3,
                        .bounds = {.min = Vec3{0.0F}, .max = Vec3{1.0F}, .valid = true}}};
    const std::uint64_t key = assets::plant_versions_key(mesh);
    CHECK(assets::plant_versions_key(assets::MeshData{mesh}) == key);

    const auto changed = [&](auto&& change) {
        assets::MeshData other = mesh;
        change(other);
        return assets::plant_versions_key(other) != key;
    };
    CHECK(changed([](assets::MeshData& other) { other.positions[2][1] = 1.001F; }));
    CHECK(changed([](assets::MeshData& other) { other.attributes[1].uv[0] = 0.5F; }));
    CHECK(changed([](assets::MeshData& other) { other.indices = {0, 2, 1}; }));
    CHECK(changed([](assets::MeshData& other) { other.sub_meshes[0].bounds.max.y = 2.0F; }));
    CHECK(changed([](assets::MeshData& other) { other.sub_meshes.clear(); }));
}
