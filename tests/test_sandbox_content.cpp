#include <aurore/assets/asset_metadata.hpp>
#include <aurore/assets/material_asset.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

#include "../editor/scene_assets.hpp"
#include "counting_device.hpp"

using aurore::assets::AssetKind;
using aurore::assets::AssetMetadata;
using aurore::assets::CatalogEntry;
using aurore::assets::compute_content_hash;
using aurore::assets::kTextureSlotCount;
using aurore::assets::load_material_file;
using aurore::assets::ResolveStatus;
using aurore::assets::serialize_material;
using aurore::assets::TextureRole;
using aurore::assets::TextureSlot;
using aurore::core::AssetId;
using aurore::editor::SceneAssets;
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

// The four Poly Haven CC0 props (0033:T001, ADR-0030 section 2): the folder/file stem and the
// model's extent in meters along x, y and z as its glTF accessors record it (feet at y = 0).
struct PropFacts {
    const char* id;
    float extent[3];
};
constexpr PropFacts kProps[] = {
    {"wooden_crate_02", {0.529F, 0.445F, 1.166F}}, // the body sub-mesh; the lid is a second node
    {"Barrel_01", {0.563F, 0.880F, 0.563F}},
    {"concrete_road_barrier", {1.545F, 0.831F, 0.639F}},
    {"painted_wooden_bench", {1.165F, 0.889F, 0.497F}},
};

} // namespace

TEST_CASE("the committed Sandbox content catalogs cleanly by kind", "[assets][content]") {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());

    CHECK(manager.database.catalog().diagnostics().empty());
    // sphere.glb, NormalTangentTest.gltf and the four Poly Haven props (0033:T001); 15 ambientCG
    // maps, the model's 3 PNGs and 3 maps per prop; 3 ambientCG materials, one per prop and the
    // NormalTangentTest plaque's (0033:T001a); the terrain's 7 ambientCG dirt and grass maps
    // (0037:T002b); the five Poly Haven vegetation models, their 21 maps and 7 materials
    // (0038:T004b); the mannequin with its 2 materials (0054:T001).
    CHECK(manager.database.catalog().entries_of_kind(AssetKind::Mesh).size() == 12);
    CHECK(manager.database.catalog().entries_of_kind(AssetKind::Texture).size() == 58);
    CHECK(manager.database.catalog().entries_of_kind(AssetKind::Material).size() == 17);
    // The licensed Poly Haven sky (0024:T002).
    CHECK(manager.database.catalog().entries_of_kind(AssetKind::Environment).size() == 1);
}

TEST_CASE("every committed sidecar matches its file and every id is unique", "[assets][content]") {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());

    std::unordered_set<AssetId> ids;
    for (const AssetKind kind :
         {AssetKind::Mesh, AssetKind::Texture, AssetKind::Material, AssetKind::Environment}) {
        for (const CatalogEntry& entry : manager.database.catalog().entries_of_kind(kind)) {
            INFO(entry.relative_path.generic_string());
            const std::filesystem::path source = sandbox_assets() / entry.relative_path;
            REQUIRE(std::filesystem::is_regular_file(source));
            const AssetMetadata sidecar =
                nlohmann::json::parse(read_text(source.string() + ".meta.json"))
                    .get<AssetMetadata>();
            CHECK(sidecar.id == entry.id);
            CHECK(sidecar.kind == kind);
            // The recorded hash is the file's current content: no committed asset was altered.
            CHECK(sidecar.content_hash == compute_content_hash(source).value());
            CHECK(ids.insert(entry.id).second);
        }
    }
    CHECK(ids.size() == 88);
}

TEST_CASE("the three material sets resolve with five distinct textures each",
          "[assets][content][material]") {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());

    std::unordered_set<AssetId> all_textures;
    for (const char* set : kMaterialSets) {
        INFO(set);
        const std::filesystem::path relative =
            std::filesystem::path("Materials") / (std::string(set) + ".material.json");
        const auto id = manager.database.resolve_path(relative);
        REQUIRE(id.has_value());
        REQUIRE(manager.resolve_material(*id).status == ResolveStatus::Loaded);

        const aurore::residency::ResidentMaterial* resident = manager.find_material(*id);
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
    CHECK(manager.residency.material_table().size() == 3);
}

TEST_CASE("the NormalTangentTest model and its PNG textures load from the project",
          "[assets][content]") {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());

    const std::filesystem::path folder = std::filesystem::path("Models") / "NormalTangentTest";
    const auto model = manager.database.resolve_path(folder / "NormalTangentTest.gltf");
    REQUIRE(model.has_value());
    CHECK(manager.resolve(*model).status == ResolveStatus::Loaded);
    REQUIRE(manager.find(*model) != nullptr);
    CHECK(manager.find(*model)->index_count > 0);

    for (const char* name : {"NormalTangentTest_BaseColor.png", "NormalTangentTest_Normal.png",
                             "NormalTangentTest_OcclusionRoughnessMetallic.png"}) {
        INFO(name);
        const auto id = manager.database.resolve_path(folder / name);
        REQUIRE(id.has_value());
        CHECK(manager.resolve_texture(*id, TextureRole::Data).status == ResolveStatus::Loaded);
        const aurore::rhi::Texture* gpu = manager.find_texture(*id, TextureRole::Data);
        REQUIRE(gpu != nullptr);
        CHECK(device.texture_desc(*gpu)->width == 2048);
        CHECK(device.texture_desc(*gpu)->height == 2048);
    }

    // Its material (0033:T001a, the starter scene's plaque): the base colour, the normal map and
    // the packed occlusion/roughness/metallic map, in the writer's exact format.
    const std::filesystem::path relative = folder / "NormalTangentTest.material.json";
    const auto material = manager.database.resolve_path(relative);
    REQUIRE(material.has_value());
    REQUIRE(manager.resolve_material(*material).status == ResolveStatus::Loaded);
    const aurore::residency::ResidentMaterial* resident = manager.find_material(*material);
    REQUIRE(resident != nullptr);
    const auto texture_at = [&](TextureSlot slot) {
        return resident->asset.textures[static_cast<std::size_t>(slot)];
    };
    CHECK(texture_at(TextureSlot::BaseColor) ==
          manager.database.resolve_path(folder / "NormalTangentTest_BaseColor.png"));
    CHECK(texture_at(TextureSlot::Normal) ==
          manager.database.resolve_path(folder / "NormalTangentTest_Normal.png"));
    const auto orm =
        manager.database.resolve_path(folder / "NormalTangentTest_OcclusionRoughnessMetallic.png");
    CHECK(texture_at(TextureSlot::Occlusion) == orm);
    CHECK(texture_at(TextureSlot::Roughness) == orm);
    CHECK(texture_at(TextureSlot::Metallic) == orm);
    CHECK(serialize_material(load_material_file(sandbox_assets() / relative)) ==
          read_text(sandbox_assets() / relative));
}

TEST_CASE("the four Poly Haven props import in meters with their textured materials",
          "[assets][content][material]") {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());

    for (const PropFacts& prop : kProps) {
        INFO(prop.id);
        const std::filesystem::path folder = std::filesystem::path("Props") / prop.id;

        // The mesh: geometry only (KI-0011), in meters, standing on y = 0.
        const auto mesh =
            manager.database.resolve_path(folder / (std::string(prop.id) + "_1k.gltf"));
        REQUIRE(mesh.has_value());
        CHECK(manager.resolve(*mesh).status == ResolveStatus::Loaded);
        const aurore::assets::MeshAsset* asset = manager.find(*mesh);
        REQUIRE(asset != nullptr);
        CHECK(asset->index_count > 0);
        // Sub-mesh bounds are in each mesh's own space (node transforms apply when the model is
        // placed as entities), so the first sub-mesh - the whole model, or the crate's body - is
        // measured. The crate's lid is a second sub-mesh, its node 0.42 m above the body's.
        const bool crate = std::string(prop.id) == "wooden_crate_02";
        REQUIRE(asset->sub_meshes.size() == (crate ? 2U : 1U));
        const aurore::assets::MeshBounds& bounds = asset->sub_meshes[0].bounds;
        REQUIRE(bounds.valid);
        const aurore::core::Vec3 size = bounds.max - bounds.min;
        CHECK(bounds.min.y > -0.02F);
        CHECK(std::abs(size.x - prop.extent[0]) < 0.03F);
        CHECK(std::abs(size.y - prop.extent[1]) < 0.03F);
        CHECK(std::abs(size.z - prop.extent[2]) < 0.03F);

        // The material: diff as base colour, nor_gl as normal, the packed arm map in the
        // occlusion, roughness and metallic slots; every slot resolves to a 1024x1024 image.
        const std::filesystem::path relative = folder / (std::string(prop.id) + ".material.json");
        const auto material = manager.database.resolve_path(relative);
        REQUIRE(material.has_value());
        REQUIRE(manager.resolve_material(*material).status == ResolveStatus::Loaded);
        const aurore::residency::ResidentMaterial* resident = manager.find_material(*material);
        REQUIRE(resident != nullptr);
        const auto texture_at = [&](TextureSlot slot) {
            return resident->asset.textures[static_cast<std::size_t>(slot)];
        };
        const AssetId arm = texture_at(TextureSlot::Occlusion);
        CHECK(texture_at(TextureSlot::Roughness) == arm);
        CHECK(texture_at(TextureSlot::Metallic) == arm);
        CHECK(texture_at(TextureSlot::BaseColor) != arm);
        CHECK(texture_at(TextureSlot::Normal) != arm);
        CHECK(texture_at(TextureSlot::BaseColor) != texture_at(TextureSlot::Normal));
        for (std::size_t slot = 0; slot < kTextureSlotCount; ++slot) {
            INFO(slot);
            REQUIRE(resident->texture_indices[slot] != aurore::rhi::kInvalidBindlessIndex);
            const aurore::rhi::Texture* gpu =
                manager.find_texture(resident->asset.textures[slot],
                                     aurore::assets::role_of(static_cast<TextureSlot>(slot)));
            REQUIRE(gpu != nullptr);
            CHECK(device.texture_desc(*gpu)->width == 1024);
            CHECK(device.texture_desc(*gpu)->height == 1024);
        }
        // The file is already in the writer's exact format.
        CHECK(serialize_material(load_material_file(sandbox_assets() / relative)) ==
              read_text(sandbox_assets() / relative));
    }
    CHECK(manager.residency.material_table().size() == 4);
}