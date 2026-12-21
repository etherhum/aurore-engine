// Built into aurore_asset_tests, which links aurore_assets alone: the link itself proves that the
// importers and decoders need no RHI (ADR-0045 Decision 4).
#include <aurore/assets/asset_database.hpp>
#include <aurore/assets/asset_metadata.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

#include "project_test_support.hpp"

using aurore::assets::AssetDatabase;
using aurore::assets::AssetKind;
using aurore::assets::ImportError;
using aurore::assets::load_project;
using aurore::assets::MaterialAsset;
using aurore::assets::PendingImport;
using aurore::assets::ResolveStatus;
using aurore::core::AssetId;
using aurore::test::TempDir;
using Catch::Matchers::ContainsSubstring;

namespace {

struct DatabaseProject {
    TempDir dir{"aurore_asset_database_"};
    AssetDatabase database;

    DatabaseProject() {
        aurore::test::write_project(dir.root);
        database.open_project(load_project(dir.root).value());
    }

    std::filesystem::path add(const std::filesystem::path& fixture) const {
        std::filesystem::path target = assets() / fixture.filename();
        std::filesystem::copy_file(fixture, target);
        return target;
    }
    std::filesystem::path assets() const {
        return dir.root / "Assets";
    }
};

std::filesystem::path model(const char* name) {
    return std::filesystem::path(AURORE_GLTF_FIXTURES_DIR) / name;
}
std::filesystem::path image(const char* name) {
    return std::filesystem::path(AURORE_IMAGE_FIXTURES_DIR) / name;
}

std::filesystem::path sidecar_of(std::filesystem::path source) {
    source += ".meta.json";
    return source;
}

std::string read_text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

// A 2x1 Radiance image: two flat RGBE pixels of value 1.
std::filesystem::path write_hdr(const std::filesystem::path& path) {
    std::ofstream file(path, std::ios::binary);
    file << "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 2\n";
    for (int pixel = 0; pixel < 2; ++pixel) {
        file << '\x80' << '\x80' << '\x80' << '\x81';
    }
    return path;
}

} // namespace

TEST_CASE("the database imports and decodes every kind without a device", "[assets][database]") {
    DatabaseProject project;
    AssetDatabase& database = project.database;

    const AssetId mesh = database.import_project_mesh(project.add(model("triangle.glb"))).id;
    const AssetId texture = database.import_project_texture(project.add(image("rgba_4x2.png")));
    const AssetId environment =
        database.import_project_environment(write_hdr(project.assets() / "sky.hdr"));
    const AssetId material = database.create_material_asset("m.material.json", MaterialAsset{});
    CHECK(database.catalog().size() == 4);

    const auto loaded_mesh = database.load_mesh(mesh);
    REQUIRE(loaded_mesh.has_value());
    CHECK(loaded_mesh->mesh.positions.size() == 3);
    CHECK(loaded_mesh->mesh.attributes.size() == 3);
    CHECK(loaded_mesh->mesh.indices.size() == 3);
    CHECK(loaded_mesh->mesh.sub_meshes.size() == 1);
    CHECK(loaded_mesh->nodes.size() == 1);

    const auto loaded_texture = database.load_texture(texture);
    REQUIRE(loaded_texture.has_value());
    CHECK(loaded_texture->width == 4);
    CHECK(loaded_texture->height == 2);
    CHECK(loaded_texture->rgba8.size() == 4 * 2 * 4);

    const auto loaded_environment = database.load_environment(environment);
    REQUIRE(loaded_environment.has_value());
    CHECK(loaded_environment->width == 2);

    const auto loaded_material = database.load_material(material);
    REQUIRE(loaded_material.has_value());
    CHECK(*loaded_material == MaterialAsset{});
}

TEST_CASE("importing again keeps the id and the sidecar byte for byte", "[assets][database]") {
    DatabaseProject project;
    const std::filesystem::path source = project.add(model("triangle.glb"));
    const AssetId first = project.database.import_project_mesh(source).id;
    const std::string sidecar = read_text(sidecar_of(source));

    CHECK(project.database.import_project_mesh(source).id == first);
    CHECK(read_text(sidecar_of(source)) == sidecar);

    AssetDatabase reopened;
    reopened.open_project(load_project(project.dir.root).value());
    CHECK(reopened.resolve_path("triangle.glb") == first);
}

TEST_CASE("an import that is not committed leaves no sidecar and no entry", "[assets][database]") {
    DatabaseProject project;
    const std::filesystem::path source = project.add(model("triangle.glb"));

    SECTION("a new file") {
        {
            PendingImport pending = project.database.begin_project_mesh_import(source);
            CHECK(std::filesystem::exists(sidecar_of(source)));
            // Moving it hands the cleanup over, it does not run it.
            const PendingImport moved = std::move(pending);
            CHECK(std::filesystem::exists(sidecar_of(source)));
        }
        CHECK_FALSE(std::filesystem::exists(sidecar_of(source)));
        CHECK(project.database.catalog().size() == 0);
    }
    SECTION("a file that already had a sidecar keeps it") {
        const AssetId id = AssetId::generate();
        aurore::test::write_sidecar(source, id);
        CHECK(project.database.begin_project_mesh_import(source).id() == id);
        CHECK(std::filesystem::exists(sidecar_of(source)));
    }
    SECTION("a refused model") {
        const std::filesystem::path bad = project.add(model("reject_skin.gltf"));
        CHECK_THROWS_AS(project.database.import_project_mesh(bad), ImportError);
        CHECK_FALSE(std::filesystem::exists(sidecar_of(bad)));
        CHECK(project.database.catalog().size() == 0);
    }
    SECTION("a refused image") {
        const std::filesystem::path bad = project.add(image("truncated.png"));
        CHECK_THROWS_AS(project.database.import_project_texture(bad), std::runtime_error);
        CHECK_FALSE(std::filesystem::exists(sidecar_of(bad)));
    }
}

TEST_CASE("a failed load is an error with its status and cause", "[assets][database]") {
    DatabaseProject project;
    AssetDatabase& database = project.database;

    const auto unknown = database.load_mesh(AssetId::generate());
    REQUIRE_FALSE(unknown.has_value());
    CHECK(unknown.error().status == ResolveStatus::NotInCatalog);

    const std::filesystem::path png = project.add(image("rgba_4x2.png"));
    const AssetId texture = database.import_project_texture(png);
    const auto wrong = database.load_mesh(texture);
    REQUIRE_FALSE(wrong.has_value());
    CHECK(wrong.error().status == ResolveStatus::WrongKind);

    std::filesystem::copy_file(image("truncated.png"), png,
                               std::filesystem::copy_options::overwrite_existing);
    const auto truncated = database.load_texture(texture);
    REQUIRE_FALSE(truncated.has_value());
    CHECK(truncated.error().status == ResolveStatus::ImportFailed);
    CHECK_THAT(truncated.error().detail, ContainsSubstring("rgba_4x2.png failed: "));

    std::filesystem::remove(png);
    const auto missing = database.load_texture(texture);
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error().status == ResolveStatus::SourceMissing);
}

TEST_CASE("save_material rewrites the file and keeps its identity", "[assets][database]") {
    DatabaseProject project;
    AssetDatabase& database = project.database;
    const AssetId id = database.create_material_asset("m.material.json", MaterialAsset{});
    const std::filesystem::path sidecar = sidecar_of(project.assets() / "m.material.json");
    const std::string before = read_text(sidecar);

    MaterialAsset edited;
    edited.roughness_factor = 0.25F;
    CHECK(database.save_material(id, edited).saved);

    const auto loaded = database.load_material(id);
    REQUIRE(loaded.has_value());
    CHECK(*loaded == edited);
    const std::string after = read_text(sidecar);
    CHECK(after != before); // the content hash follows the file
    CHECK_THAT(after, ContainsSubstring(id.to_string()));

    CHECK_FALSE(database.save_material(AssetId::generate(), edited).saved);
}
