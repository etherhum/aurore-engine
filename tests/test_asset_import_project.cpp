#include <aurore/assets/asset_catalog.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "../editor/scene_assets.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::AssetCatalog;
using aurore::assets::AssetKind;
using aurore::assets::ImportError;
using aurore::assets::ImportErrorKind;
using aurore::assets::inspect_gltf_model;
using aurore::core::AssetId;
using aurore::editor::SceneAssets;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using aurore::test::write_project;
using aurore::test::write_sidecar;
using Catch::Matchers::ContainsSubstring;

namespace {

const std::filesystem::path kFixtures = AURORE_GLTF_FIXTURES_DIR;

// A temp project with the fixture `name` copied to Assets/<relative>.
struct Fixture {
    TempDir dir{"aurore_import_project_"};
    std::filesystem::path file;

    Fixture(const std::string& name, const std::filesystem::path& relative) {
        write_project(dir.root, "Import");
        file = dir.root / "Assets" / relative;
        std::filesystem::create_directories(file.parent_path());
        std::filesystem::copy_file(kFixtures / name, file);
    }
    [[nodiscard]] aurore::assets::Project open() const {
        return aurore::assets::load_project(dir.root).value();
    }
    [[nodiscard]] std::filesystem::path sidecar() const {
        return std::filesystem::path(file.string() + ".meta.json");
    }
};

} // namespace

TEST_CASE("inspect_gltf_model validates like the import and names the files a copy needs",
          "[assets][import]") {
    CHECK(inspect_gltf_model(kFixtures / "triangle.glb").empty());
    CHECK(inspect_gltf_model(kFixtures / "nested_nodes.gltf").empty()); // data: URI only

    const auto external = inspect_gltf_model(kFixtures / "triangle_external.gltf");
    REQUIRE(external.size() == 1);
    CHECK(external.front() == std::filesystem::path("triangle_external.bin"));

    SECTION("a refused file throws the same ImportError the import would") {
        try {
            static_cast<void>(inspect_gltf_model(kFixtures / "reject_skin.gltf"));
            FAIL("expected an ImportError");
        } catch (const ImportError& e) {
            CHECK(e.kind() == ImportErrorKind::InvalidAttribute);
        }
        try {
            static_cast<void>(inspect_gltf_model(kFixtures / "reject_missing_buffer.gltf"));
            FAIL("expected an ImportError");
        } catch (const ImportError& e) {
            CHECK(e.kind() == ImportErrorKind::MissingBuffer);
        }
    }
}

TEST_CASE("inspect_gltf_model decodes and de-duplicates external buffer paths",
          "[assets][import]") {
    const TempDir dir("aurore_inspect_uri_");
    std::string text;
    {
        std::ifstream in(kFixtures / "triangle_external.gltf", std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const std::string original = "triangle_external.bin";
    const std::size_t at = text.find(original);
    REQUIRE(at != std::string::npos);
    text.replace(at, original.size(), "my%20buffer.bin");
    aurore::test::write_text_file(dir.root / "model.gltf", text);
    std::filesystem::copy_file(kFixtures / "triangle_external.bin", dir.root / "my buffer.bin");

    const auto external = inspect_gltf_model(dir.root / "model.gltf");
    REQUIRE(external.size() == 1);
    CHECK(external.front() == std::filesystem::path("my buffer.bin"));
}

TEST_CASE("AssetCatalog::add equals what a rescan finds and refuses duplicates",
          "[assets][catalog]") {
    const Fixture fixture("triangle.glb", "Models/tri/triangle.glb");
    AssetCatalog catalog = AssetCatalog::scan(fixture.open().assets_dir());
    CHECK(catalog.size() == 0);

    const AssetId id = AssetId::generate();
    REQUIRE(catalog.add(id, "Models/tri/triangle.glb", AssetKind::Mesh));
    REQUIRE(catalog.find(id) != nullptr);
    CHECK(catalog.find(id)->relative_path == std::filesystem::path("Models/tri/triangle.glb"));
    CHECK(catalog.find_path("Models/tri/../tri/triangle.glb") == catalog.find(id));
    CHECK(catalog.size() == 1);

    CHECK_FALSE(catalog.add(id, "Other/file.glb", AssetKind::Mesh)); // id already present
    CHECK_FALSE(catalog.add(AssetId::generate(), "Models/tri/triangle.glb",
                            AssetKind::Mesh)); // path already present
    CHECK(catalog.size() == 1);
    CHECK(catalog.find_path("Other/file.glb") == nullptr);
}

TEST_CASE("import_project_mesh imports in place, writes the sidecar and catalogs the file",
          "[assets][import]") {
    const Fixture fixture("triangle.glb", "Models/tri/triangle.glb");
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(fixture.open());
    REQUIRE_FALSE(std::filesystem::exists(fixture.sidecar()));

    const auto imported = manager.import_project_mesh(fixture.file);

    CHECK_FALSE(imported.id.is_null());
    CHECK(std::filesystem::exists(fixture.sidecar()));
    CHECK(manager.database.resolve_path("Models/tri/triangle.glb") == imported.id);
    REQUIRE(manager.find(imported.id) != nullptr);
    CHECK(manager.find(imported.id)->sub_meshes.size() == 1);
    REQUIRE(manager.find_nodes(imported.id) != nullptr);
    CHECK(manager.find_nodes(imported.id)->front().name == "Tri");
    CHECK(device.buffers_created() == 3); // positions, indices, attributes

    SECTION("importing it again reuses the id and uploads nothing") {
        const auto again = manager.import_project_mesh(fixture.file);
        CHECK(again.id == imported.id);
        CHECK(device.buffers_created() == 3);
    }
    SECTION("a fresh manager resolves the same id from the sidecar alone (a rescan agrees)") {
        CountingDevice other_device;
        aurore::assets::AssetDatabase other_db;
        aurore::residency::ResidencyManager other_gpu{other_device, other_db,
                                                      aurore::core::jobs::engine_pool()};
        SceneAssets other{other_db, other_gpu};
        other.database.open_project(fixture.open());
        CHECK(other.database.resolve_path("Models/tri/triangle.glb") == imported.id);
        CHECK(other.resolve(imported.id).ok());
    }
    SECTION("a differently spelled path to the same file is the same asset") {
        const auto spelled =
            fixture.file.parent_path() / ".." / "tri" / "." / fixture.file.filename();
        CHECK(manager.import_project_mesh(spelled).id == imported.id);
    }
}

TEST_CASE("import_project_mesh refuses what it cannot import and leaves nothing behind",
          "[assets][import]") {
    SECTION("no project open") {
        const Fixture fixture("triangle.glb", "a.glb");
        CountingDevice device;
        aurore::assets::AssetDatabase manager_db;
        aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                        aurore::core::jobs::engine_pool()};
        SceneAssets manager{manager_db, manager_gpu};
        CHECK_THROWS_AS(manager.import_project_mesh(fixture.file), std::runtime_error);
        CHECK_FALSE(std::filesystem::exists(fixture.sidecar()));
    }
    SECTION("a file outside Assets/") {
        const Fixture fixture("triangle.glb", "a.glb");
        const TempDir other("aurore_import_outside_");
        const std::filesystem::path outside = other.root / "outside.glb";
        std::filesystem::copy_file(kFixtures / "triangle.glb", outside);
        CountingDevice device;
        aurore::assets::AssetDatabase manager_db;
        aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                        aurore::core::jobs::engine_pool()};
        SceneAssets manager{manager_db, manager_gpu};
        manager.database.open_project(fixture.open());
        CHECK_THROWS_WITH(manager.import_project_mesh(outside),
                          ContainsSubstring("not inside the project's Assets folder"));
        CHECK_FALSE(std::filesystem::exists(outside.string() + ".meta.json"));
        CHECK(device.buffers_created() == 0);
    }
    SECTION("a folder is not a file") {
        const Fixture fixture("triangle.glb", "Models/a.glb");
        CountingDevice device;
        aurore::assets::AssetDatabase manager_db;
        aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                        aurore::core::jobs::engine_pool()};
        SceneAssets manager{manager_db, manager_gpu};
        manager.database.open_project(fixture.open());
        CHECK_THROWS_AS(manager.import_project_mesh(fixture.file.parent_path()),
                        std::runtime_error);
        CHECK_FALSE(std::filesystem::exists(fixture.file.parent_path().string() + ".meta.json"));
    }
    SECTION("a refused model: ImportError, no sidecar, no cache, no catalog entry") {
        const Fixture fixture("reject_skin.gltf", "Models/skin.gltf");
        CountingDevice device;
        aurore::assets::AssetDatabase manager_db;
        aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                        aurore::core::jobs::engine_pool()};
        SceneAssets manager{manager_db, manager_gpu};
        manager.database.open_project(fixture.open());
        CHECK_THROWS_AS(manager.import_project_mesh(fixture.file), ImportError);
        CHECK_FALSE(std::filesystem::exists(fixture.sidecar()));
        CHECK(manager.database.catalog().size() == 0);
        CHECK(manager.database.resolve_path("Models/skin.gltf") == std::nullopt);
        CHECK(device.buffers_created() == 0);
    }
    SECTION("a failing upload: nothing leaked, the new sidecar removed again") {
        const Fixture fixture("triangle.glb", "Models/tri.glb");
        CountingDevice device;
        device.fail_creation_at(2);
        aurore::assets::AssetDatabase manager_db;
        aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                        aurore::core::jobs::engine_pool()};
        SceneAssets manager{manager_db, manager_gpu};
        manager.database.open_project(fixture.open());
        CHECK_THROWS_AS(manager.import_project_mesh(fixture.file), std::runtime_error);
        CHECK(device.live_buffers() == 0);
        CHECK_FALSE(std::filesystem::exists(fixture.sidecar()));
        CHECK(manager.database.catalog().size() == 0);
    }
    SECTION("a failure keeps a sidecar that already existed") {
        const Fixture fixture("reject_skin.gltf", "Models/skin.gltf");
        const AssetId id = AssetId::generate();
        write_sidecar(fixture.file, id);
        CountingDevice device;
        aurore::assets::AssetDatabase manager_db;
        aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                        aurore::core::jobs::engine_pool()};
        SceneAssets manager{manager_db, manager_gpu};
        manager.database.open_project(fixture.open());
        CHECK_THROWS_AS(manager.import_project_mesh(fixture.file), ImportError);
        CHECK(std::filesystem::exists(fixture.sidecar()));
    }
    SECTION("an id the catalog maps to another file is ambiguous") {
        const Fixture fixture("triangle.glb", "Models/one.glb");
        const AssetId id = AssetId::generate();
        write_sidecar(fixture.file, id);
        const std::filesystem::path copy = fixture.file.parent_path() / "two.glb";
        std::filesystem::copy_file(fixture.file, copy);
        write_sidecar(copy, id); // the same id on a second file
        CountingDevice device;
        aurore::assets::AssetDatabase manager_db;
        aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                        aurore::core::jobs::engine_pool()};
        SceneAssets manager{manager_db, manager_gpu};
        manager.database.open_project(fixture.open()); // the scan keeps "one.glb" (sorted first)
        REQUIRE(manager.database.resolve_path("Models/one.glb") == id);

        CHECK_THROWS_WITH(manager.import_project_mesh(copy), ContainsSubstring("already used by"));
        CHECK(device.buffers_created() == 0);
        CHECK(manager.find(id) == nullptr);
    }
}
