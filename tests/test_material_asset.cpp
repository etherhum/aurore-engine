#include <aurore/assets/asset_metadata.hpp>
#include <aurore/assets/material_asset.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "project_test_support.hpp"

using aurore::assets::AssetId;
using aurore::assets::load_material_file;
using aurore::assets::MaterialAsset;
using aurore::assets::MaterialFileError;
using aurore::assets::parse_material;
using aurore::assets::role_of;
using aurore::assets::serialize_material;
using aurore::assets::slot_key;
using aurore::assets::TextureRole;
using aurore::assets::TextureSlot;
using aurore::assets::validate_material;
using aurore::assets::write_material_file;
using aurore::test::count_temporary_files;
using aurore::test::TempDir;
using aurore::test::write_text_file;
using Catch::Matchers::ContainsSubstring;

namespace {

MaterialAsset parse_text(const std::string& text) {
    return parse_material(nlohmann::json::parse(text));
}

std::string read_text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

} // namespace

TEST_CASE("slots map to the documented keys and colour-space roles", "[assets][material]") {
    CHECK(slot_key(TextureSlot::BaseColor) == "base_color");
    CHECK(slot_key(TextureSlot::Normal) == "normal");
    CHECK(slot_key(TextureSlot::Roughness) == "roughness");
    CHECK(slot_key(TextureSlot::Metallic) == "metallic");
    CHECK(slot_key(TextureSlot::Occlusion) == "occlusion");
    CHECK(role_of(TextureSlot::BaseColor) == TextureRole::Color);
    for (const TextureSlot data : {TextureSlot::Normal, TextureSlot::Roughness,
                                   TextureSlot::Metallic, TextureSlot::Occlusion}) {
        CHECK(role_of(data) == TextureRole::Data);
    }
}

TEST_CASE("absent keys take the glTF defaults and unknown keys are ignored", "[assets][material]") {
    const MaterialAsset minimal = parse_text(R"({"format_version": 1})");
    CHECK(minimal == MaterialAsset{});
    for (const float component : minimal.base_color_factor) {
        CHECK(component == 1.0F);
    }
    CHECK(minimal.roughness_factor == 1.0F);
    CHECK(minimal.metallic_factor == 1.0F);
    CHECK(minimal.normal_scale == 1.0F);
    CHECK(minimal.occlusion_strength == 1.0F);
    for (const AssetId& texture : minimal.textures) {
        CHECK(texture.is_null());
    }

    const MaterialAsset with_extras = parse_text(
        R"({"format_version": 1, "emissive_factor": [1, 0, 0], "roughness_factor": 0.25,
            "textures": {"emissive": "00000000-0000-4000-8000-000000000001"}})");
    MaterialAsset expected;
    expected.roughness_factor = 0.25F;
    CHECK(with_extras == expected);
    // Unknown keys never come back out.
    CHECK(serialize_material(with_extras).find("emissive") == std::string::npos);
}

TEST_CASE("a material round-trips parse and write with identical values", "[assets][material]") {
    MaterialAsset material;
    material.base_color_factor = {0.1F, 0.3F, 0.7F, 1.0F};
    material.roughness_factor = 0.55F;
    material.metallic_factor = 0.2F;
    material.normal_scale = 1.75F;
    material.occlusion_strength = 0.9F;
    material.texture(TextureSlot::BaseColor) = AssetId::generate();
    material.texture(TextureSlot::Roughness) = AssetId::generate();
    material.texture(TextureSlot::Occlusion) = material.texture(TextureSlot::Roughness);

    const std::string text = serialize_material(material);
    const MaterialAsset reread = parse_text(text);

    CHECK(reread == material);
    // The text is stable: writing what was read changes nothing.
    CHECK(serialize_material(reread) == text);
    // Floats appear as short decimals, not as their exact binary expansion.
    CHECK_THAT(text, ContainsSubstring("0.1"));
    CHECK(text.find("0.100000") == std::string::npos);
    // Empty slots have no key.
    CHECK(text.find("\"normal\"") == std::string::npos);
    CHECK(text.find("\"metallic\"") == std::string::npos);
    CHECK_THAT(text, ContainsSubstring("\"base_color\""));
}

TEST_CASE("every float in the allowed range survives a write and read unchanged",
          "[assets][material]") {
    for (const float value : {0.0F, 1.0F, 0.1F, 0.2F, 0.3F, 1.0F / 3.0F, 0.999999F, 1.0e-7F,
                              std::nextafter(1.0F, 0.0F)}) {
        MaterialAsset material;
        material.roughness_factor = value;
        material.normal_scale = value * 8.0F;
        CHECK(parse_text(serialize_material(material)) == material);
    }
}

TEST_CASE("an invalid material is refused with the offending key named",
          "[assets][material][invalid]") {
    struct Case {
        const char* json;
        const char* expected;
    };
    const std::vector<Case> cases = {
        {"[1, 2]", "JSON object"},
        {R"({})", "format_version"},
        {R"({"format_version": "1"})", "format_version"},
        {R"({"format_version": 2})", "unsupported material format_version 2"},
        {R"({"format_version": 0})", "unsupported material format_version 0"},
        {R"({"format_version": 1, "roughness_factor": "rough"})", "roughness_factor"},
        {R"({"format_version": 1, "metallic_factor": true})", "metallic_factor"},
        {R"({"format_version": 1, "roughness_factor": -0.1})", "roughness_factor"},
        {R"({"format_version": 1, "roughness_factor": 1.5})", "roughness_factor"},
        {R"({"format_version": 1, "metallic_factor": 1.01})", "metallic_factor"},
        {R"({"format_version": 1, "normal_scale": -1})", "normal_scale"},
        {R"({"format_version": 1, "normal_scale": 1e300})", "normal_scale"},
        {R"({"format_version": 1, "occlusion_strength": 2})", "occlusion_strength"},
        {R"({"format_version": 1, "occlusion_strength": -0.5})", "occlusion_strength"},
        {R"({"format_version": 1, "base_color_factor": [1, 1, 1]})", "base_color_factor"},
        {R"({"format_version": 1, "base_color_factor": [1, 1, 1, 2]})", "base_color_factor[3]"},
        {R"({"format_version": 1, "base_color_factor": [1, "x", 1, 1]})", "base_color_factor[1]"},
        {R"({"format_version": 1, "base_color_factor": 1})", "base_color_factor"},
        {R"({"format_version": 1, "textures": []})", "'textures' must be an object"},
        {R"({"format_version": 1, "textures": {"normal": 7}})", "textures.normal"},
        {R"({"format_version": 1, "textures": {"normal": "not-a-uuid"}})", "textures.normal"},
        {R"({"format_version": 1, "textures": {"metallic": null}})", "textures.metallic"},
        {R"({"format_version": 1, "textures":
             {"occlusion": "00000000-0000-0000-0000-000000000000"}})",
         "null id"},
    };
    for (const Case& test : cases) {
        INFO(test.json);
        CHECK_THROWS_AS(parse_text(test.json), MaterialFileError);
        CHECK_THROWS_WITH(parse_text(test.json), ContainsSubstring(test.expected));
    }
}

TEST_CASE("validate_material refuses non-finite values that JSON cannot carry",
          "[assets][material][invalid]") {
    MaterialAsset material;
    material.roughness_factor = std::numeric_limits<float>::quiet_NaN();
    CHECK_THROWS_WITH(validate_material(material), ContainsSubstring("roughness_factor"));
    CHECK_THROWS_AS(serialize_material(material), MaterialFileError);

    material = MaterialAsset{};
    material.base_color_factor[2] = std::numeric_limits<float>::infinity();
    CHECK_THROWS_WITH(validate_material(material), ContainsSubstring("base_color_factor[2]"));

    material = MaterialAsset{};
    material.normal_scale = std::numeric_limits<float>::infinity();
    CHECK_THROWS_AS(validate_material(material), MaterialFileError);
}

TEST_CASE("a material file is read, written atomically and replaced", "[assets][material][io]") {
    const TempDir dir("aurore_material_io_");
    const std::filesystem::path path = dir.root / "Materials" / "steel.material.json";

    SECTION("load names the file for every failure") {
        CHECK_THROWS_WITH(load_material_file(path), ContainsSubstring("steel.material.json") &&
                                                        ContainsSubstring("cannot open"));
        write_text_file(path, "{ not json");
        CHECK_THROWS_WITH(load_material_file(path), ContainsSubstring("steel.material.json") &&
                                                        ContainsSubstring("not valid JSON"));
        write_text_file(path, R"({"format_version": 1, "roughness_factor": 9})");
        CHECK_THROWS_WITH(load_material_file(path), ContainsSubstring("steel.material.json") &&
                                                        ContainsSubstring("roughness_factor"));
    }

    SECTION("write replaces the content and leaves no temporary file") {
        std::filesystem::create_directories(path.parent_path());
        write_text_file(path, R"({"format_version": 1, "roughness_factor": 0.5})");
        MaterialAsset material;
        material.metallic_factor = 0.75F;

        write_material_file(path, material);

        CHECK(load_material_file(path) == material);
        CHECK(read_text(path) == serialize_material(material));
        CHECK(count_temporary_files(dir.root) == 0);
    }

    SECTION("a failed write keeps the old file and leaves no temporary file") {
        std::filesystem::create_directories(path.parent_path());
        MaterialAsset original;
        original.roughness_factor = 0.4F;
        write_material_file(path, original);

        MaterialAsset invalid;
        invalid.roughness_factor = 4.0F;
        CHECK_THROWS_AS(write_material_file(path, invalid), MaterialFileError);
        CHECK(load_material_file(path) == original);

        // The folder does not exist: nothing can be written, nothing is left behind.
        const std::filesystem::path missing = dir.root / "NoSuchFolder" / "x.material.json";
        CHECK_THROWS_AS(write_material_file(missing, original), std::runtime_error);
        CHECK_FALSE(std::filesystem::exists(missing));
        CHECK(count_temporary_files(dir.root) == 0);
    }
}

TEST_CASE("an unrelated file named like the temporary file is never touched",
          "[assets][material][io]") {
    const TempDir dir("aurore_material_tmp_");
    const std::filesystem::path path = dir.root / "steel.material.json";
    write_text_file(path.string() + ".tmp", "somebody's own file");

    write_material_file(path, MaterialAsset{});
    CHECK(read_text(path.string() + ".tmp") == "somebody's own file");
    CHECK(load_material_file(path) == MaterialAsset{});

    // A failing write must not delete it either.
    MaterialAsset invalid;
    invalid.metallic_factor = 3.0F;
    CHECK_THROWS_AS(write_material_file(path, invalid), MaterialFileError);
    CHECK(read_text(path.string() + ".tmp") == "somebody's own file");
    // Only that one file remains: the writer's own temporary names are gone.
    CHECK(count_temporary_files(dir.root) == 1);
}

TEST_CASE("the foliage keys are read, validated and written only when they are not the defaults",
          "[assets][material][foliage]") {
    // 0038:T001 (ADR-0037 section 2 and its 0038:T001 amendment): optional keys with
    // format_version 1.
    const MaterialAsset opaque = parse_text(R"({"format_version": 1})");
    CHECK(opaque.alpha_mode == aurore::assets::AlphaMode::Opaque);
    CHECK(opaque.alpha_cutoff == 0.5F);
    CHECK_FALSE(opaque.double_sided);
    CHECK(opaque.translucency == 0.0F);
    // An opaque material's file has none of the keys, so files an earlier build wrote are
    // rewritten byte for byte.
    const std::string opaque_text = serialize_material(opaque);
    for (const char* key : {"alpha_mode", "alpha_cutoff", "double_sided", "translucency"}) {
        CAPTURE(key);
        CHECK(opaque_text.find(key) == std::string::npos);
    }

    const MaterialAsset leaf = parse_text(
        R"({"format_version": 1, "alpha_mode": "mask", "alpha_cutoff": 0.35,
            "double_sided": true, "translucency": 0.6})");
    CHECK(leaf.alpha_mode == aurore::assets::AlphaMode::Mask);
    CHECK(leaf.alpha_cutoff == 0.35F);
    CHECK(leaf.double_sided);
    CHECK(leaf.translucency == 0.6F);
    const std::string leaf_text = serialize_material(leaf);
    CHECK_THAT(leaf_text, ContainsSubstring("\"alpha_mode\": \"mask\""));
    CHECK_THAT(leaf_text, ContainsSubstring("\"alpha_cutoff\": 0.35"));
    CHECK_THAT(leaf_text, ContainsSubstring("\"double_sided\": true"));
    CHECK_THAT(leaf_text, ContainsSubstring("\"translucency\": 0.6"));
    CHECK(parse_text(leaf_text) == leaf);
    CHECK(serialize_material(parse_text(leaf_text)) == leaf_text);

    // Each key alone round-trips too (only the changed one is written).
    MaterialAsset sided;
    sided.double_sided = true;
    const std::string sided_text = serialize_material(sided);
    CHECK(sided_text.find("alpha_mode") == std::string::npos);
    CHECK(parse_text(sided_text) == sided);
    CHECK(aurore::assets::alpha_mode_key(aurore::assets::AlphaMode::Mask) == "mask");
    CHECK(aurore::assets::alpha_mode_key(aurore::assets::AlphaMode::Opaque) == "opaque");
}

TEST_CASE("an invalid foliage key is refused with the key named", "[assets][material][foliage]") {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {R"({"format_version": 1, "alpha_mode": "blend"})", "alpha_mode"},
        {R"({"format_version": 1, "alpha_mode": 1})", "alpha_mode"},
        {R"({"format_version": 1, "alpha_cutoff": 1.5})", "alpha_cutoff"},
        {R"({"format_version": 1, "alpha_cutoff": -0.1})", "alpha_cutoff"},
        {R"({"format_version": 1, "alpha_cutoff": "half"})", "alpha_cutoff"},
        {R"({"format_version": 1, "double_sided": 1})", "double_sided"},
        {R"({"format_version": 1, "translucency": 2})", "translucency"},
    };
    for (const auto& [text, key] : cases) {
        CAPTURE(text);
        CHECK_THROWS_WITH(parse_text(text), ContainsSubstring(key));
    }
    MaterialAsset bad;
    bad.translucency = std::numeric_limits<float>::quiet_NaN();
    CHECK_THROWS_AS(validate_material(bad), MaterialFileError);
}
