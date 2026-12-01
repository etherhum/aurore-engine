#include <aurore/assets/asset_manager.hpp>
#include <aurore/assets/asset_metadata.hpp>
#include <aurore/assets/material_asset.hpp>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "counting_device.hpp"

using aurore::assets::AssetId;
using aurore::assets::AssetKind;
using aurore::assets::AssetManager;
using aurore::assets::AssetMetadata;
using aurore::assets::CatalogEntry;
using aurore::assets::compute_content_hash;
using aurore::assets::kTextureSlotCount;
using aurore::assets::load_material_file;
using aurore::assets::ResolveStatus;
using aurore::assets::serialize_material;
using aurore::assets::TextureRole;
using aurore::assets::TextureSlot;
using aurore::test::CountingDevice;

namespace {

std::filesystem::path sandbox_assets() {
    return std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets";
}

std::string read_text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

constexpr const char* kMaterialSets[] = {"CorrugatedSteel009", "Rock051", "WoodFloor043"};

} // namespace

TEST_CASE("the committed Sandbox content catalogs cleanly by kind", "[assets][content]") {
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR));

    CHECK(manager.catalog().diagnostics().empty());
    // sphere.glb and NormalTangentTest.gltf; 15 ambientCG maps and the model's 3 PNGs; 3 materials.
    CHECK(manager.catalog().entries_of_kind(AssetKind::Mesh).size() == 2);
    CHECK(manager.catalog().entries_of_kind(AssetKind::Texture).size() == 18);
    CHECK(manager.catalog().entries_of_kind(AssetKind::Material).size() == 3);
    // The licensed Poly Haven sky (0024:T002).
    CHECK(manager.catalog().entries_of_kind(AssetKind::Environment).size() == 1);
}

TEST_CASE("every committed sidecar matches its file and every id is unique", "[assets][content]") {
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR));

    std::unordered_set<AssetId> ids;
    for (const AssetKind kind :
         {AssetKind::Mesh, AssetKind::Texture, AssetKind::Material, AssetKind::Environment}) {
        for (const CatalogEntry& entry : manager.catalog().entries_of_kind(kind)) {
            INFO(entry.relative_path.generic_string());
            const std::filesystem::path source = sandbox_assets() / entry.relative_path;
            REQUIRE(std::filesystem::is_regular_file(source));
            const AssetMetadata sidecar =
                nlohmann::json::parse(read_text(source.string() + ".meta.json"))
                    .get<AssetMetadata>();
            CHECK(sidecar.id == entry.id);
            CHECK(sidecar.kind == kind);
            // The recorded hash is the file's current content: no committed asset was altered.
            CHECK(sidecar.content_hash == compute_content_hash(source));
            CHECK(ids.insert(entry.id).second);
        }
    }
    CHECK(ids.size() == 24);
}

TEST_CASE("the three material sets resolve with five distinct textures each",
          "[assets][content][material]") {
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR));

    std::unordered_set<AssetId> all_textures;
    for (const char* set : kMaterialSets) {
        INFO(set);
        const std::filesystem::path relative =
            std::filesystem::path("Materials") / (std::string(set) + ".material.json");
        const auto id = manager.resolve_path(relative);
        REQUIRE(id.has_value());
        REQUIRE(manager.resolve_material(*id).status == ResolveStatus::Loaded);

        const aurore::assets::ResidentMaterial* resident = manager.find_material(*id);
        REQUIRE(resident != nullptr);
        std::unordered_set<AssetId> textures;
        std::set<std::uint32_t> slots;
        for (std::size_t slot = 0; slot < kTextureSlotCount; ++slot) {
            const AssetId texture = resident->asset.textures[slot];
            REQUIRE_FALSE(texture.is_null());
            textures.insert(texture);
            all_textures.insert(texture);
            // Every slot resolved to a live bindless texture.
            CHECK(resident->texture_indices[slot] != aurore::rhi::kInvalidBindlessIndex);
            slots.insert(resident->texture_indices[slot]);
            // 1K ambientCG maps: the five files are five distinct images.
            const aurore::rhi::Texture* gpu = manager.find_texture(
                texture, aurore::assets::role_of(static_cast<TextureSlot>(slot)));
            REQUIRE(gpu != nullptr);
            const auto* desc = device.texture_desc(*gpu);
            REQUIRE(desc != nullptr);
            CHECK(desc->width == 1024);
            // Rock051 is a 1024x1024 tile; the wood and steel tiles are 1024x512 (non-square).
            CHECK(desc->height == (std::string(set) == "Rock051" ? 1024U : 512U));
            CHECK(desc->generate_mips);
        }
        CHECK(textures.size() == 5);
        CHECK(slots.size() == 5);

        // The file is already in the writer's exact format.
        const std::filesystem::path file = sandbox_assets() / relative;
        CHECK(serialize_material(load_material_file(file)) == read_text(file));
    }
    CHECK(all_textures.size() == 15);
    CHECK(device.live_textures() == 15);
    CHECK(device.live_materials() == 3);
}

TEST_CASE("the NormalTangentTest model and its PNG textures load from the project",
          "[assets][content]") {
    CountingDevice device;
    AssetManager manager(device);
    manager.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR));

    const std::filesystem::path folder = std::filesystem::path("Models") / "NormalTangentTest";
    const auto model = manager.resolve_path(folder / "NormalTangentTest.gltf");
    REQUIRE(model.has_value());
    CHECK(manager.resolve(*model).status == ResolveStatus::Loaded);
    REQUIRE(manager.find(*model) != nullptr);
    CHECK(manager.find(*model)->index_count > 0);

    for (const char* name : {"NormalTangentTest_BaseColor.png", "NormalTangentTest_Normal.png",
                             "NormalTangentTest_OcclusionRoughnessMetallic.png"}) {
        INFO(name);
        const auto id = manager.resolve_path(folder / name);
        REQUIRE(id.has_value());
        CHECK(manager.resolve_texture(*id, TextureRole::Data).status == ResolveStatus::Loaded);
        const aurore::rhi::Texture* gpu = manager.find_texture(*id, TextureRole::Data);
        REQUIRE(gpu != nullptr);
        CHECK(device.texture_desc(*gpu)->width == 2048);
        CHECK(device.texture_desc(*gpu)->height == 2048);
    }
}
