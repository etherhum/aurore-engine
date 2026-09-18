#include <aurore/assets/asset_id.hpp>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include <unordered_set>

using aurore::assets::AssetId;

TEST_CASE("AssetId::generate() produces non-null, distinct ids", "[assets]") {
    const AssetId a = AssetId::generate();
    const AssetId b = AssetId::generate();

    CHECK_FALSE(a.is_null());
    CHECK_FALSE(b.is_null());
    CHECK_FALSE(a == b);
}

TEST_CASE("AssetId::generate() sets UUIDv4 version/variant bits", "[assets]") {
    const AssetId id = AssetId::generate();
    CHECK((id.bytes[6] & 0xF0) == 0x40); // version 4
    CHECK((id.bytes[8] & 0xC0) == 0x80); // variant 10xx
}

TEST_CASE("AssetId::null() is the all-zero sentinel", "[assets]") {
    const AssetId id = AssetId::null();
    CHECK(id.is_null());
    for (const std::uint8_t byte : id.bytes) {
        CHECK(byte == 0);
    }
}

TEST_CASE("AssetId::to_string()/from_string() round-trip", "[assets]") {
    const AssetId original = AssetId::generate();
    const std::string text = original.to_string();
    CHECK(text.size() == 36);

    const AssetId parsed = AssetId::from_string(text);
    CHECK(parsed == original);
}

TEST_CASE("AssetId::null() round-trips through to_string()/from_string()", "[assets]") {
    const AssetId null_id = AssetId::null();
    CHECK(null_id.to_string() == "00000000-0000-0000-0000-000000000000");
    CHECK(AssetId::from_string(null_id.to_string()) == null_id);
}

TEST_CASE("AssetId::from_string() rejects malformed input", "[assets]") {
    CHECK_THROWS(AssetId::from_string("not-a-uuid"));
    CHECK_THROWS(AssetId::from_string(""));
    CHECK_THROWS(AssetId::from_string("3fa85f64571745"
                                      "62b3fc2c963f66afa6")); // missing dashes
}

TEST_CASE("AssetId JSON round-trip via to_json/from_json", "[assets]") {
    const AssetId original = AssetId::generate();

    nlohmann::json j;
    aurore::assets::to_json(j, original);
    CHECK(j.is_string());
    CHECK(j.get<std::string>() == original.to_string());

    AssetId parsed{};
    aurore::assets::from_json(j, parsed);
    CHECK(parsed == original);
}

TEST_CASE("AssetId is usable as an unordered_set/map key", "[assets]") {
    // Exercises std::hash<AssetId> - required by plan.md's
    // AssetManager::cache_ (std::unordered_map<AssetId, MeshAsset>, T006).
    std::unordered_set<AssetId> ids;
    for (int i = 0; i < 100; ++i) {
        ids.insert(AssetId::generate());
    }
    CHECK(ids.size() == 100); // no collisions across 100 generations.
}
