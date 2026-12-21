#include <aurore/assets/asset_catalog.hpp>
#include <aurore/assets/asset_metadata.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>

#include "../editor/scene_assets.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::AssetCatalog;
using aurore::assets::AssetKind;
using aurore::assets::AssetMetadata;
using aurore::assets::CatalogDiagnostic;
using aurore::assets::load_or_create_sidecar;
using aurore::assets::ResolveStatus;
using aurore::core::AssetId;
using aurore::editor::SceneAssets;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using aurore::test::write_project;
using aurore::test::write_sidecar;
using aurore::test::write_text_file;
using Catch::Matchers::ContainsSubstring;

namespace {

std::string read_text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

void write_sidecar_text(const std::filesystem::path& source, const std::string& body) {
    write_text_file(source.string() + ".meta.json", body);
}

} // namespace

TEST_CASE("the committed mesh sidecar is read and rewritten byte-identically", "[assets][kind]") {
    const std::filesystem::path sidecar =
        std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "sphere.glb.meta.json";
    const std::string original = read_text(sidecar);
    REQUIRE_FALSE(original.empty());

    const AssetMetadata metadata = nlohmann::json::parse(original).get<AssetMetadata>();

    CHECK(metadata.kind == AssetKind::Mesh);
    CHECK(metadata.id.to_string() == "bccf2b88-8a2d-4ac3-a426-39bbf26d7a7d");
    // The writer omits the key for meshes, so the file does not change.
    CHECK(nlohmann::json(metadata).dump(2) == original);
    CHECK_FALSE(nlohmann::json(metadata).contains("kind"));
}

TEST_CASE("a sidecar records its kind: texture and material write it, mesh omits it",
          "[assets][kind]") {
    const TempDir dir("aurore_kind_sidecar_");
    write_text_file(dir.root / "a.png", "x");
    write_text_file(dir.root / "b.material.json", "x");
    write_text_file(dir.root / "c.glb", "x");

    const AssetMetadata texture =
        load_or_create_sidecar(dir.root / "a.png", "texture_image", 1, AssetKind::Texture).value();
    const AssetMetadata material = load_or_create_sidecar(dir.root / "b.material.json",
                                                          "material_json", 1, AssetKind::Material)
                                       .value();
    const AssetMetadata mesh =
        load_or_create_sidecar(dir.root / "c.glb", "gltf_mesh_importer", 1).value();

    CHECK(texture.kind == AssetKind::Texture);
    CHECK(material.kind == AssetKind::Material);
    CHECK(mesh.kind == AssetKind::Mesh);
    CHECK_THAT(read_text(dir.root / "a.png.meta.json"), ContainsSubstring("\"kind\": \"texture\""));
    CHECK_THAT(read_text(dir.root / "b.material.json.meta.json"),
               ContainsSubstring("\"kind\": \"material\""));
    CHECK(read_text(dir.root / "c.glb.meta.json").find("kind") == std::string::npos);

    // An existing sidecar is returned as stored, whatever kind the caller asks for.
    const AssetMetadata again =
        load_or_create_sidecar(dir.root / "a.png", "texture_image", 1, AssetKind::Mesh).value();
    CHECK(again == texture);
}

TEST_CASE("the catalog carries each sidecar's kind and lists a kind in path order",
          "[assets][kind][catalog]") {
    const TempDir dir("aurore_kind_catalog_");
    const AssetId mesh = AssetId::generate();
    const AssetId texture_b = AssetId::generate();
    const AssetId texture_a = AssetId::generate();
    const AssetId material = AssetId::generate();
    write_sidecar(dir.root / "rock.glb", mesh);
    write_sidecar(dir.root / "Textures" / "b.png", texture_b, AssetKind::Texture);
    write_sidecar(dir.root / "Textures" / "a.jpg", texture_a, AssetKind::Texture);
    write_sidecar(dir.root / "Materials" / "m.material.json", material, AssetKind::Material);
    // A sidecar that spells the default out is a mesh too.
    const AssetId explicit_mesh = AssetId::generate();
    write_sidecar_text(dir.root / "tree.glb",
                       R"({"id": ")" + explicit_mesh.to_string() +
                           R"(", "content_hash": "0", "importer_name": "i", "importer_version": 1,
                           "kind": "mesh"})");

    AssetCatalog catalog = AssetCatalog::scan(dir.root);

    CHECK(catalog.diagnostics().empty());
    CHECK(catalog.find(mesh)->kind == AssetKind::Mesh);
    CHECK(catalog.find(explicit_mesh)->kind == AssetKind::Mesh);
    CHECK(catalog.find(texture_a)->kind == AssetKind::Texture);
    CHECK(catalog.find(material)->kind == AssetKind::Material);

    const auto textures = catalog.entries_of_kind(AssetKind::Texture);
    REQUIRE(textures.size() == 2);
    CHECK(textures[0].id == texture_a);
    CHECK(textures[1].id == texture_b);
    CHECK(catalog.entries_of_kind(AssetKind::Material).size() == 1);
    CHECK(catalog.entries_of_kind(AssetKind::Mesh).size() == 2);

    // A runtime add keeps the catalog equal to a rescan, kind included, and is a copy-out view.
    const AssetId added = AssetId::generate();
    REQUIRE(catalog.add(added, "Materials/new.material.json", AssetKind::Material));
    CHECK(catalog.find(added)->kind == AssetKind::Material);
    CHECK(catalog.entries_of_kind(AssetKind::Material).size() == 2);
    CHECK(textures.size() == 2);
}

TEST_CASE("an unknown or malformed kind skips the entry with its own diagnostic",
          "[assets][kind][catalog][invalid]") {
    const TempDir dir("aurore_kind_unknown_");
    const AssetId good = AssetId::generate();
    write_sidecar(dir.root / "good.glb", good);
    const std::string head =
        R"({"id": ")" + AssetId::generate().to_string() +
        R"(", "content_hash": "0", "importer_name": "i", "importer_version": 1)";
    write_sidecar_text(dir.root / "shader.glb", head + R"(, "kind": "shader"})");
    write_sidecar_text(dir.root / "number.glb", head + R"(, "kind": 3})");
    write_sidecar_text(dir.root / "upper.glb", head + R"(, "kind": "Mesh"})");

    const AssetCatalog catalog = AssetCatalog::scan(dir.root);

    CHECK(catalog.size() == 1);
    CHECK(catalog.find(good) != nullptr);
    REQUIRE(catalog.diagnostics().size() == 3);
    for (const CatalogDiagnostic& diagnostic : catalog.diagnostics()) {
        CHECK(diagnostic.kind == CatalogDiagnostic::Kind::UnknownKind);
        CHECK_THAT(diagnostic.detail, ContainsSubstring("unknown asset kind"));
    }
}

TEST_CASE("an asset of another kind is a specific failure, never a mesh import",
          "[assets][kind][resolve]") {
    const TempDir dir("aurore_kind_resolve_");
    write_project(dir.root, "Kinds");
    const AssetId texture = AssetId::generate();
    const AssetId material = AssetId::generate();
    const AssetId mesh = AssetId::generate();
    write_text_file(dir.root / "Assets" / "t.png", "not a mesh");
    write_sidecar(dir.root / "Assets" / "t.png", texture, AssetKind::Texture);
    write_text_file(dir.root / "Assets" / "m.material.json", "{}");
    write_sidecar(dir.root / "Assets" / "m.material.json", material, AssetKind::Material);
    write_text_file(dir.root / "Assets" / "x.glb", "x");
    write_sidecar(dir.root / "Assets" / "x.glb", mesh);

    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(dir.root).value());

    const auto as_mesh = manager.resolve(texture);
    CHECK(as_mesh.status == ResolveStatus::WrongKind);
    CHECK_THAT(as_mesh.detail, ContainsSubstring("texture asset, not a mesh"));
    CHECK(manager.resolve(material).status == ResolveStatus::WrongKind);
    CHECK(manager.find(texture) == nullptr);
    CHECK(device.buffers_created() == 0);

    CHECK(manager.resolve_texture(mesh, aurore::assets::TextureRole::Color).status ==
          ResolveStatus::WrongKind);
    CHECK(manager.resolve_texture(material, aurore::assets::TextureRole::Data).status ==
          ResolveStatus::WrongKind);
    CHECK(manager.resolve_material(texture).status == ResolveStatus::WrongKind);
    CHECK(manager.resolve_material(mesh).status == ResolveStatus::WrongKind);
    CHECK(device.textures_created() == 0);
    CHECK(manager.residency.material_table().size() == 0);

    // The file-based entry points refuse another kind's file too, leaving its sidecar alone.
    const std::string sidecar_before = read_text(dir.root / "Assets" / "t.png.meta.json");
    CHECK_THROWS_WITH(manager.import_project_mesh(dir.root / "Assets" / "t.png"),
                      ContainsSubstring("texture asset, not a mesh"));
    CHECK_THROWS_WITH(manager.load_mesh(dir.root / "Assets" / "t.png"),
                      ContainsSubstring("texture asset, not a mesh"));
    CHECK(read_text(dir.root / "Assets" / "t.png.meta.json") == sidecar_before);
    CHECK(manager.database.catalog().find(texture)->kind == AssetKind::Texture);
}
