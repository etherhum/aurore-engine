#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "../editor/environment_import.hpp"
#include "../editor/scene_assets.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::AssetKind;
using aurore::core::AssetId;
using aurore::editor::import_environment;
using aurore::editor::SceneAssets;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using Catch::Matchers::ContainsSubstring;

namespace {

namespace fs = std::filesystem;

// An 8 x 4 Radiance image of four identical new-style RLE scanlines (the narrowest width that is
// run-length encoded; 2:1, so the importer accepts it).
std::string valid_hdr_bytes() {
    std::string bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 8\n";
    const std::vector<unsigned> scanline = {2,  2,  0,   8,   136, 128, 8, 0, 16, 32, 48,  64,
                                            80, 96, 112, 132, 0,   4,   1, 2, 3,  4,  136, 129};
    for (int row = 0; row < 4; ++row) {
        for (const unsigned value : scanline) {
            bytes.push_back(static_cast<char>(value));
        }
    }
    return bytes;
}

void write_binary(const fs::path& path, const std::string& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

// An editor session over a temp project plus a folder standing for "outside the project".
struct Session {
    TempDir project_dir{"aurore_env_import_"};
    TempDir outside{"aurore_env_outside_"};
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};

    Session() {
        aurore::test::write_project(project_dir.root, "EnvImport");
        manager.database.open_project(aurore::assets::load_project(project_dir.root).value());
    }
    [[nodiscard]] fs::path environments() const {
        return project_dir.root / "Assets" / "Environments";
    }
    [[nodiscard]] std::size_t environment_entries() const {
        return manager.database.catalog().entries_of_kind(AssetKind::Environment).size();
    }
    // Every file under the project, to prove a refusal wrote nothing.
    [[nodiscard]] std::vector<std::string> files() const {
        std::vector<std::string> names;
        for (const auto& entry : fs::recursive_directory_iterator(project_dir.root)) {
            names.push_back(entry.path().lexically_relative(project_dir.root).generic_string());
        }
        std::ranges::sort(names);
        return names;
    }
};

} // namespace

TEST_CASE("an environment from outside the project is copied, registered and listed",
          "[editor][environment][import]") {
    Session session;
    const fs::path source = session.outside.root / "dawn.hdr";
    write_binary(source, valid_hdr_bytes());

    const auto result = import_environment(session.manager.database, source);

    REQUIRE(result.ok);
    CHECK_THAT(result.message, ContainsSubstring("dawn.hdr"));
    CHECK(fs::exists(session.environments() / "dawn.hdr"));
    CHECK(fs::exists(session.environments() / "dawn.hdr.meta.json"));
    CHECK(fs::exists(source)); // the original is a copy source, never moved
    const auto* entry = session.manager.database.catalog().find(result.id);
    REQUIRE(entry != nullptr);
    CHECK(entry->kind == AssetKind::Environment);
    CHECK(entry->relative_path.generic_string() == "Environments/dawn.hdr");
    CHECK(session.environment_entries() == 1);
    // The imported file is usable: it resolves and becomes the resident environment.
    CHECK(session.manager.resolve_environment(result.id).ok());
    CHECK(session.manager.find_environment(result.id) != nullptr);
}

TEST_CASE("a file already inside the project is registered in place and keeps its id",
          "[editor][environment][import]") {
    Session session;
    const fs::path inside = session.project_dir.root / "Assets" / "Skies" / "noon.hdr";
    write_binary(inside, valid_hdr_bytes());

    const auto first = import_environment(session.manager.database, inside);
    REQUIRE(first.ok);
    CHECK_FALSE(fs::exists(session.environments())); // nothing was copied
    CHECK(session.manager.database.catalog().find(first.id)->relative_path.generic_string() ==
          "Skies/noon.hdr");

    const auto again = import_environment(session.manager.database, inside);
    REQUIRE(again.ok);
    CHECK(again.id == first.id);
    CHECK(session.environment_entries() == 1);
}

TEST_CASE("importing the same outside file twice is refused and overwrites nothing",
          "[editor][environment][import]") {
    Session session;
    const fs::path source = session.outside.root / "dusk.hdr";
    write_binary(source, valid_hdr_bytes());
    const auto first = import_environment(session.manager.database, source);
    REQUIRE(first.ok);
    const std::vector<std::string> before = session.files();

    const auto second = import_environment(session.manager.database, source);

    CHECK_FALSE(second.ok);
    CHECK_THAT(second.message, ContainsSubstring("already exists"));
    CHECK(second.id == AssetId::null());
    CHECK(session.files() == before);
    CHECK(session.environment_entries() == 1);
}

TEST_CASE("a refused image changes nothing and says why", "[editor][environment][import]") {
    Session session;
    const std::vector<std::string> before = session.files();

    SECTION("not a Radiance image") {
        const fs::path source = session.outside.root / "photo.hdr";
        write_binary(source, std::string("\x89PNG\r\n\x1a\n") + std::string(100, '0'));
        const auto result = import_environment(session.manager.database, source);
        CHECK_FALSE(result.ok);
        CHECK_THAT(result.message, ContainsSubstring("neither #?RADIANCE nor #?RGBE"));
    }
    SECTION("not 2:1") {
        const fs::path source = session.outside.root / "square.hdr";
        std::string bytes = valid_hdr_bytes();
        bytes.replace(bytes.find("-Y 4 +X 8"), 9, "-Y 8 +X 8");
        write_binary(source, bytes);
        const auto result = import_environment(session.manager.database, source);
        CHECK_FALSE(result.ok);
        CHECK_THAT(result.message, ContainsSubstring("2:1"));
    }
    SECTION("truncated pixel data") {
        const fs::path source = session.outside.root / "cut.hdr";
        write_binary(source, valid_hdr_bytes().substr(0, 60));
        const auto result = import_environment(session.manager.database, source);
        CHECK_FALSE(result.ok);
        CHECK_THAT(result.message, ContainsSubstring("truncated"));
    }
    SECTION("the file does not exist") {
        const auto result =
            import_environment(session.manager.database, session.outside.root / "no.hdr");
        CHECK_FALSE(result.ok);
        CHECK_THAT(result.message, ContainsSubstring("is not a file"));
    }
    SECTION("a refused file inside the project gets no sidecar") {
        const fs::path inside = session.project_dir.root / "Assets" / "bad.hdr";
        write_binary(inside, "not an image at all");
        const std::vector<std::string> with_file = session.files();
        const auto result = import_environment(session.manager.database, inside);
        CHECK_FALSE(result.ok);
        CHECK(session.files() == with_file);
        CHECK_FALSE(fs::exists(inside.string() + ".meta.json"));
        CHECK(session.environment_entries() == 0);
        return;
    }
    // A refused outside file leaves neither the copy nor the Environments folder behind.
    CHECK(session.files() == before);
    CHECK(session.environment_entries() == 0);
}

TEST_CASE("an in-project file whose sidecar id belongs to another file is refused",
          "[editor][environment][import]") {
    Session session;
    const fs::path first = session.outside.root / "a" / "sky.hdr";
    write_binary(first, valid_hdr_bytes());
    const auto imported = import_environment(session.manager.database, first);
    REQUIRE(imported.ok);

    // A second project file that carries the first one's sidecar id.
    const fs::path clone = session.project_dir.root / "Assets" / "clone.hdr";
    write_binary(clone, valid_hdr_bytes());
    aurore::test::write_sidecar(clone, imported.id, AssetKind::Environment);
    const std::vector<std::string> before = session.files();

    const auto result = import_environment(session.manager.database, clone);

    CHECK_FALSE(result.ok);
    CHECK_THAT(result.message, ContainsSubstring("already used by"));
    CHECK(session.files() == before);
    CHECK(session.environment_entries() == 1);
}

TEST_CASE("no open project is a refusal, not a crash", "[editor][environment][import]") {
    TempDir outside("aurore_env_none_");
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    const fs::path source = outside.root / "sky.hdr";
    write_binary(source, valid_hdr_bytes());

    const auto result = import_environment(manager.database, source);

    CHECK_FALSE(result.ok);
    CHECK_THAT(result.message, ContainsSubstring("no project is open"));
}

TEST_CASE("an id already used by another file is refused after a copy and the copy is removed",
          "[editor][environment][import]") {
    Session session;
    const fs::path first = session.outside.root / "a" / "sky.hdr";
    write_binary(first, valid_hdr_bytes());
    const auto imported = import_environment(session.manager.database, first);
    REQUIRE(imported.ok);

    // The destination of the next import already has a sidecar (but no image) that carries the
    // first environment's id, so the copy succeeds and the registration then fails.
    const fs::path other = session.outside.root / "b" / "dusk.hdr";
    write_binary(other, valid_hdr_bytes());
    aurore::test::write_sidecar(session.environments() / "dusk.hdr", imported.id,
                                AssetKind::Environment);
    const std::vector<std::string> before = session.files();

    const auto result = import_environment(session.manager.database, other);

    CHECK_FALSE(result.ok);
    CHECK_THAT(result.message, ContainsSubstring("already used by"));
    CHECK_FALSE(fs::exists(session.environments() / "dusk.hdr")); // the copy was rolled back
    CHECK(session.files() == before);
    CHECK(session.environment_entries() == 1);
}

TEST_CASE("a file whose sidecar says it is not an environment is refused",
          "[editor][environment][import]") {
    Session session;
    const fs::path inside = session.project_dir.root / "Assets" / "model.hdr";
    write_binary(inside, valid_hdr_bytes());
    aurore::test::write_sidecar(inside, AssetId::generate(), AssetKind::Mesh);
    const std::vector<std::string> before = session.files();

    const auto result = import_environment(session.manager.database, inside);

    CHECK_FALSE(result.ok);
    CHECK_THAT(result.message, ContainsSubstring("not an environment"));
    CHECK(session.files() == before);
    CHECK(session.environment_entries() == 0);
}
