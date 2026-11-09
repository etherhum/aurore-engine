#include <aurore/assets/asset_catalog.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <filesystem>
#include <map>
#include <string>

#include "project_test_support.hpp"

using aurore::assets::AssetCatalog;
using aurore::assets::AssetId;
using aurore::assets::CatalogDiagnostic;
using aurore::test::TempDir;
using aurore::test::write_sidecar;
using aurore::test::write_text_file;
using Catch::Matchers::ContainsSubstring;

namespace {

std::size_t count_files(const std::filesystem::path& root) {
    std::size_t count = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        count += entry.is_regular_file() ? 1U : 0U;
    }
    return count;
}

} // namespace

TEST_CASE("AssetCatalog::scan maps every sidecar id to its source path relative to Assets",
          "[assets][catalog]") {
    const TempDir dir("aurore_catalog_scan_");
    const AssetId a = AssetId::generate();
    const AssetId b = AssetId::generate();
    write_text_file(dir.root / "rock.glb", "x");
    write_sidecar(dir.root / "rock.glb", a);
    write_text_file(dir.root / "Models" / "tree" / "tree.gltf", "x");
    write_sidecar(dir.root / "Models" / "tree" / "tree.gltf", b);
    write_text_file(dir.root / "Models" / "readme.txt", "not an asset");

    const AssetCatalog catalog = AssetCatalog::scan(dir.root);

    REQUIRE(catalog.size() == 2);
    REQUIRE(catalog.find(a) != nullptr);
    CHECK(catalog.find(a)->relative_path.generic_string() == "rock.glb");
    REQUIRE(catalog.find(b) != nullptr);
    CHECK(catalog.find(b)->relative_path.generic_string() == "Models/tree/tree.gltf");
    CHECK(catalog.diagnostics().empty());
    CHECK(catalog.find(AssetId::generate()) == nullptr);

    SECTION("find_path matches a normalized relative source path") {
        REQUIRE(catalog.find_path("Models/tree/tree.gltf") != nullptr);
        CHECK(catalog.find_path("Models/tree/tree.gltf")->id == b);
        REQUIRE(catalog.find_path("Models/./extra/../tree/tree.gltf") != nullptr);
        CHECK(catalog.find_path("Models/./extra/../tree/tree.gltf")->id == b);
        CHECK(catalog.find_path("Models/tree/other.gltf") == nullptr);
        CHECK(catalog.find_path("tree.gltf") == nullptr);
    }
}

TEST_CASE("AssetCatalog::scan only reads: it writes no catalog file and mints no sidecar",
          "[assets][catalog]") {
    const TempDir dir("aurore_catalog_readonly_");
    write_text_file(dir.root / "with_sidecar.glb", "x");
    write_sidecar(dir.root / "with_sidecar.glb", AssetId::generate());
    write_text_file(dir.root / "no_sidecar.glb", "x");
    const std::size_t before = count_files(dir.root);

    const AssetCatalog catalog = AssetCatalog::scan(dir.root);

    CHECK(count_files(dir.root) == before);
    CHECK(catalog.size() == 1);
    // A source without a sidecar has no identity, so nothing in the catalog refers to it.
    CHECK(catalog.find_path("no_sidecar.glb") == nullptr);
}

TEST_CASE("A project folder moved to another location catalogs identically", "[assets][catalog]") {
    const TempDir dir("aurore_catalog_move_");
    const AssetId a = AssetId::generate();
    const AssetId b = AssetId::generate();
    const auto before_root = dir.root / "ProjectA" / "Assets";
    write_text_file(before_root / "one.glb", "x");
    write_sidecar(before_root / "one.glb", a);
    write_text_file(before_root / "sub" / "two.glb", "x");
    write_sidecar(before_root / "sub" / "two.glb", b);

    const AssetCatalog before = AssetCatalog::scan(before_root);

    const auto after_root = dir.root / "Elsewhere" / "Renamed" / "Assets";
    std::filesystem::create_directories(after_root.parent_path());
    std::filesystem::rename(before_root, after_root);
    const AssetCatalog after = AssetCatalog::scan(after_root);

    REQUIRE(after.size() == before.size());
    for (const AssetId id : {a, b}) {
        REQUIRE(before.find(id) != nullptr);
        REQUIRE(after.find(id) != nullptr);
        CHECK(after.find(id)->relative_path == before.find(id)->relative_path);
    }
}

TEST_CASE(
    "Duplicate ids resolve deterministically: first sorted sidecar wins, the rest are reported",
    "[assets][catalog]") {
    const TempDir dir("aurore_catalog_dup_");
    const AssetId shared = AssetId::generate();
    // Mixed-case names on purpose: the winner follows byte order of the relative path ("Zeta"
    // before "alpha"), while Windows enumerates case-insensitively ("alpha" first), so this fails
    // if the scan relies on directory enumeration order instead of sorting.
    write_text_file(dir.root / "alpha" / "copy.glb", "x");
    write_sidecar(dir.root / "alpha" / "copy.glb", shared);
    write_text_file(dir.root / "Zeta" / "orig.glb", "x");
    write_sidecar(dir.root / "Zeta" / "orig.glb", shared);

    const AssetCatalog catalog = AssetCatalog::scan(dir.root);

    REQUIRE(catalog.size() == 1);
    CHECK(catalog.find(shared)->relative_path.generic_string() == "Zeta/orig.glb");
    REQUIRE(catalog.diagnostics().size() == 1);
    const CatalogDiagnostic& diagnostic = catalog.diagnostics().front();
    CHECK(diagnostic.kind == CatalogDiagnostic::Kind::DuplicateId);
    CHECK(diagnostic.sidecar.generic_string() == "alpha/copy.glb.meta.json");
    CHECK_THAT(diagnostic.detail, ContainsSubstring("Zeta/orig.glb"));
    CHECK(catalog.find_path("alpha/copy.glb") == nullptr);
}

TEST_CASE("Names outside the ANSI code page keep their identity through the catalog",
          "[assets][catalog]") {
    const TempDir dir("aurore_catalog_unicode_");
    const AssetId id = AssetId::generate();
    const std::filesystem::path source = dir.root /
                                         std::filesystem::path(u8"\u30D5\u30A9\u30EB\u30C0") /
                                         std::filesystem::path(u8"\u30E2\u30C7\u30EB.glb");
    write_text_file(source, "x");
    write_sidecar(source, id);

    const AssetCatalog catalog = AssetCatalog::scan(dir.root);

    REQUIRE(catalog.size() == 1);
    REQUIRE(catalog.find(id) != nullptr);
    CHECK(catalog.find(id)->relative_path == std::filesystem::path(u8"\u30D5\u30A9\u30EB\u30C0") /
                                                 std::filesystem::path(u8"\u30E2\u30C7\u30EB.glb"));
    CHECK(std::filesystem::exists(dir.root / catalog.find(id)->relative_path));
    CHECK(catalog.find_path(std::filesystem::path(u8"\u30D5\u30A9\u30EB\u30C0") /
                            std::filesystem::path(u8"\u30E2\u30C7\u30EB.glb")) != nullptr);
    CHECK(catalog.diagnostics().empty());
}

TEST_CASE("Corrupt sidecars are skipped and named while valid neighbors still catalog",
          "[assets][catalog]") {
    const TempDir dir("aurore_catalog_corrupt_");
    const AssetId good = AssetId::generate();
    write_text_file(dir.root / "good.glb", "x");
    write_sidecar(dir.root / "good.glb", good);
    write_text_file(dir.root / "badjson.glb.meta.json", "{ not json");
    write_text_file(dir.root / "missingkey.glb.meta.json",
                    R"({"id": "bccf2b88-8a2d-4ac3-a426-39bbf26d7a7d"})");
    write_text_file(
        dir.root / "badid.glb.meta.json",
        R"({"id": "nope", "content_hash": "0", "importer_name": "x", "importer_version": 1})");
    write_text_file(
        dir.root / "nullid.glb.meta.json",
        R"({"id": "00000000-0000-0000-0000-000000000000", "content_hash": "0", "importer_name": "x", "importer_version": 1})");
    write_text_file(dir.root / ".meta.json", "{}");

    const AssetCatalog catalog = AssetCatalog::scan(dir.root);

    REQUIRE(catalog.size() == 1);
    CHECK(catalog.find(good) != nullptr);
    REQUIRE(catalog.diagnostics().size() == 5);
    std::map<std::string, std::string> by_sidecar;
    for (const CatalogDiagnostic& d : catalog.diagnostics()) {
        CHECK(d.kind == CatalogDiagnostic::Kind::CorruptSidecar);
        by_sidecar[d.sidecar.generic_string()] = d.detail;
    }
    CHECK(by_sidecar.contains("badjson.glb.meta.json"));
    CHECK(by_sidecar.contains("missingkey.glb.meta.json"));
    CHECK(by_sidecar.contains("badid.glb.meta.json"));
    CHECK_THAT(by_sidecar["nullid.glb.meta.json"], ContainsSubstring("null id"));
    CHECK_THAT(by_sidecar[".meta.json"], ContainsSubstring("no source name"));
}

TEST_CASE("A sidecar whose source file is missing still has a catalog entry", "[assets][catalog]") {
    const TempDir dir("aurore_catalog_orphan_");
    const AssetId id = AssetId::generate();
    write_sidecar(dir.root / "gone.glb", id); // no source file written

    const AssetCatalog catalog = AssetCatalog::scan(dir.root);

    REQUIRE(catalog.find(id) != nullptr);
    CHECK(catalog.find(id)->relative_path.generic_string() == "gone.glb");
    CHECK(catalog.diagnostics().empty());
}

TEST_CASE("AssetCatalog::scan of a missing folder throws", "[assets][catalog]") {
    const TempDir dir("aurore_catalog_nodir_");
    REQUIRE_THROWS_WITH(AssetCatalog::scan(dir.root / "missing"), ContainsSubstring("cannot read"));
}

TEST_CASE("The committed Sandbox project keeps sphere.glb's identity after its move",
          "[assets][catalog]") {
    const AssetCatalog catalog =
        AssetCatalog::scan(std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets");

    // The id below is sphere.glb's original sidecar id (committed before the move to the
    // Sandbox project); scenes saved earlier reference it, so it must never change.
    const AssetId sphere = AssetId::from_string("bccf2b88-8a2d-4ac3-a426-39bbf26d7a7d");
    REQUIRE(catalog.find(sphere) != nullptr);
    CHECK(catalog.find(sphere)->relative_path.generic_string() == "sphere.glb");
    CHECK(catalog.diagnostics().empty());
}

TEST_CASE("AssetCatalog::entries lists every kind in relative-path order", "[assets][catalog]") {
    using aurore::assets::AssetKind;
    const TempDir dir("aurore_catalog_entries_");
    SECTION("an empty folder lists nothing") {
        const AssetCatalog catalog = AssetCatalog::scan(dir.root);
        CHECK(catalog.entries().empty());
    }
    SECTION("one kind only") {
        write_sidecar(dir.root / "b.glb", AssetId::generate());
        write_sidecar(dir.root / "a.glb", AssetId::generate());
        const AssetCatalog catalog = AssetCatalog::scan(dir.root);
        REQUIRE(catalog.entries().size() == 2);
        CHECK(catalog.entries()[0].relative_path.generic_string() == "a.glb");
        CHECK(catalog.entries()[1].relative_path.generic_string() == "b.glb");
    }
    SECTION("mixed kinds interleave by path, not by kind") {
        write_sidecar(dir.root / "Textures" / "wood.png", AssetId::generate(), AssetKind::Texture);
        write_sidecar(dir.root / "Materials" / "wood.material.json", AssetId::generate(),
                      AssetKind::Material);
        write_sidecar(dir.root / "Models" / "tree.gltf", AssetId::generate());
        const AssetCatalog catalog = AssetCatalog::scan(dir.root);
        REQUIRE(catalog.entries().size() == 3);
        CHECK(catalog.entries()[0].relative_path.generic_string() ==
              "Materials/wood.material.json");
        CHECK(catalog.entries()[0].kind == AssetKind::Material);
        CHECK(catalog.entries()[1].relative_path.generic_string() == "Models/tree.gltf");
        CHECK(catalog.entries()[1].kind == AssetKind::Mesh);
        CHECK(catalog.entries()[2].relative_path.generic_string() == "Textures/wood.png");
        CHECK(catalog.entries()[2].kind == AssetKind::Texture);
        // The per-kind listing is the same sorted data filtered.
        REQUIRE(catalog.entries_of_kind(AssetKind::Texture).size() == 1);
        CHECK(catalog.entries_of_kind(AssetKind::Texture)[0].id == catalog.entries()[2].id);
    }
}

TEST_CASE("The catalog revision changes on add and replace and the entries view follows",
          "[assets][catalog]") {
    using aurore::assets::AssetKind;
    const TempDir dir("aurore_catalog_revision_");
    write_sidecar(dir.root / "m.glb", AssetId::generate());
    AssetCatalog catalog = AssetCatalog::scan(dir.root);
    REQUIRE(catalog.entries().size() == 1);
    const std::uint64_t initial = catalog.revision();

    SECTION("a successful add advances the revision and appears in the sorted view") {
        const AssetId added = AssetId::generate();
        REQUIRE(catalog.add(added, "A/first.png", AssetKind::Texture));
        CHECK(catalog.revision() == initial + 1);
        REQUIRE(catalog.entries().size() == 2);
        CHECK(catalog.entries()[0].id == added);
    }
    SECTION("a refused add leaves the revision and the view unchanged") {
        const AssetId existing = catalog.entries()[0].id;
        CHECK_FALSE(catalog.add(existing, "other.glb", AssetKind::Mesh));
        CHECK_FALSE(catalog.add(AssetId::generate(), "m.glb", AssetKind::Mesh));
        CHECK(catalog.revision() == initial);
        CHECK(catalog.entries().size() == 1);
    }
    SECTION("replace swaps the content and never reuses a revision") {
        const TempDir other("aurore_catalog_revision_other_");
        write_sidecar(other.root / "x.png", AssetId::generate(), AssetKind::Texture);
        write_sidecar(other.root / "y.png", AssetId::generate(), AssetKind::Texture);
        REQUIRE(catalog.add(AssetId::generate(), "extra.glb", AssetKind::Mesh));
        const std::uint64_t before = catalog.revision();

        catalog.replace(AssetCatalog::scan(other.root));

        CHECK(catalog.revision() == before + 1);
        REQUIRE(catalog.entries().size() == 2);
        CHECK(catalog.entries()[0].relative_path.generic_string() == "x.png");
        CHECK(catalog.size() == 2);
    }
}
