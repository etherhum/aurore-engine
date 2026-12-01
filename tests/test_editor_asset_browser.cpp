#include <aurore/assets/asset_catalog.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <format>
#include <string>
#include <vector>

#include "../editor/asset_browser.hpp"

using aurore::assets::AssetCatalog;
using aurore::assets::AssetId;
using aurore::assets::AssetKind;
using aurore::editor::asset_display_name;
using aurore::editor::AssetBrowser;
using aurore::editor::search_matches;

namespace {

std::vector<std::string> names_of(const AssetBrowser& browser) {
    std::vector<std::string> names;
    for (const auto& item : browser.visible()) {
        names.push_back(item.display_name);
    }
    return names;
}

// Sandbox-like content: two models, a material and a texture in folders.
AssetCatalog sample_catalog() {
    AssetCatalog catalog;
    REQUIRE(catalog.add(AssetId::generate(), "sphere.glb", AssetKind::Mesh));
    REQUIRE(catalog.add(AssetId::generate(), "Models/Tree/Tree.gltf", AssetKind::Mesh));
    REQUIRE(
        catalog.add(AssetId::generate(), "Materials/Rock051.material.json", AssetKind::Material));
    REQUIRE(catalog.add(AssetId::generate(), "Textures/Rock051/Rock051_1K-JPG_Color.jpg",
                        AssetKind::Texture));
    return catalog;
}

} // namespace

TEST_CASE("The display name is the file name without its extension", "[editor][asset_browser]") {
    CHECK(asset_display_name("sphere.glb", AssetKind::Mesh) == "sphere");
    CHECK(asset_display_name("Models/Tree/Tree.gltf", AssetKind::Mesh) == "Tree");
    CHECK(asset_display_name("Textures/Rock051/Rock051_1K-JPG_Color.jpg", AssetKind::Texture) ==
          "Rock051_1K-JPG_Color");
    // A material loses the whole ".material.json" suffix, not just ".json".
    CHECK(asset_display_name("Materials/Rock051.material.json", AssetKind::Material) == "Rock051");
    CHECK(asset_display_name("Materials/plain.json", AssetKind::Material) == "plain");
    // A name that would come out empty keeps the whole file name.
    CHECK(asset_display_name(".hidden", AssetKind::Mesh) == ".hidden");
    // Non-ASCII names keep their bytes (UTF-8, no code-page conversion).
    CHECK(asset_display_name(std::filesystem::path(u8"mod\u00e8les/caf\u00e9.glb"),
                             AssetKind::Mesh) == "caf\xC3\xA9");
}

TEST_CASE("Search matches every word, folds ASCII case and compares other bytes exactly",
          "[editor][asset_browser]") {
    CHECK(search_matches("Textures/Rock051/Rock051_Color.jpg", ""));
    CHECK(search_matches("Textures/Rock051/Rock051_Color.jpg", "   \t "));
    CHECK(search_matches("Textures/Rock051/Rock051_Color.jpg", "rock"));
    CHECK(search_matches("Textures/Rock051/Rock051_Color.jpg", "ROCK color"));
    CHECK(search_matches("Textures/Rock051/Rock051_Color.jpg", "color  textures"));
    // A word may span a path separator.
    CHECK(search_matches("Models/Tree/Tree.gltf", "models/tree"));
    // Every word must occur.
    CHECK_FALSE(search_matches("Textures/Rock051/Rock051_Color.jpg", "rock wood"));
    CHECK_FALSE(search_matches("a", "ab"));
    // ASCII folding does not extend to other characters: U+00C9 and U+00E9 differ.
    CHECK(search_matches("caf\xC3\xA9", "caf\xC3\xA9"));
    CHECK_FALSE(search_matches("caf\xC3\xA9", "CAF\xC3\x89"));
    CHECK(search_matches("caf\xC3\xA9", "CAF"));
}

TEST_CASE("The browser lists the catalog in path order and narrows it by kind and search",
          "[editor][asset_browser]") {
    const AssetCatalog catalog = sample_catalog();
    AssetBrowser browser;
    REQUIRE(browser.refresh(catalog));

    CHECK(browser.total() == 4);
    CHECK(names_of(browser) ==
          std::vector<std::string>{"Rock051", "Tree", "Rock051_1K-JPG_Color", "sphere"});
    // Paths sort as "Materials/..", "Models/..", "Textures/..", "sphere.glb" (byte order).
    CHECK(browser.visible()[0].kind == AssetKind::Material);
    CHECK(browser.visible()[0].path_text == "Materials/Rock051.material.json");

    SECTION("a kind filter hides the other kinds") {
        browser.set_kind_enabled(AssetKind::Mesh, false);
        browser.set_kind_enabled(AssetKind::Material, false);
        CHECK(names_of(browser) == std::vector<std::string>{"Rock051_1K-JPG_Color"});
        CHECK(browser.total() == 4);
    }
    SECTION("all kinds off lists nothing") {
        browser.set_kind_enabled(AssetKind::Mesh, false);
        browser.set_kind_enabled(AssetKind::Material, false);
        browser.set_kind_enabled(AssetKind::Texture, false);
        browser.set_kind_enabled(AssetKind::Environment, false);
        CHECK(browser.visible().empty());
    }
    SECTION("the search narrows the list and combines with the kind filter") {
        browser.set_search_text("rock051");
        CHECK(names_of(browser) == std::vector<std::string>{"Rock051", "Rock051_1K-JPG_Color"});
        browser.set_kind_enabled(AssetKind::Texture, false);
        CHECK(names_of(browser) == std::vector<std::string>{"Rock051"});
        browser.set_search_text("");
        CHECK(browser.visible().size() == 3);
    }
    SECTION("a search that matches nothing lists nothing") {
        browser.set_search_text("no such asset");
        CHECK(browser.visible().empty());
        CHECK(browser.total() == 4);
    }
}

TEST_CASE("The browser copes with an empty project and with a single kind",
          "[editor][asset_browser]") {
    AssetBrowser browser;
    SECTION("empty") {
        const AssetCatalog catalog;
        browser.refresh(catalog);
        CHECK(browser.total() == 0);
        CHECK(browser.visible().empty());
        CHECK(browser.selected_item() == nullptr);
    }
    SECTION("only textures") {
        AssetCatalog catalog;
        REQUIRE(catalog.add(AssetId::generate(), "a.png", AssetKind::Texture));
        browser.refresh(catalog);
        CHECK(browser.visible().size() == 1);
        browser.set_kind_enabled(AssetKind::Texture, false);
        CHECK(browser.visible().empty());
    }
}

TEST_CASE("The browser stays exact and ordered with hundreds of assets",
          "[editor][asset_browser]") {
    AssetCatalog catalog;
    constexpr int kPerKind = 300;
    for (int i = 0; i < kPerKind; ++i) {
        REQUIRE(catalog.add(AssetId::generate(), std::format("Meshes/mesh_{:03}.glb", i),
                            AssetKind::Mesh));
        REQUIRE(catalog.add(AssetId::generate(), std::format("Textures/tex_{:03}.png", i),
                            AssetKind::Texture));
        REQUIRE(catalog.add(AssetId::generate(),
                            std::format("Materials/mat_{:03}.material.json", i),
                            AssetKind::Material));
    }
    AssetBrowser browser;
    browser.refresh(catalog);

    REQUIRE(browser.total() == 3 * kPerKind);
    CHECK(browser.visible().front().path_text == "Materials/mat_000.material.json");
    CHECK(browser.visible().back().path_text == "Textures/tex_299.png");

    browser.set_search_text("tex_29");
    CHECK(browser.visible().size() == 10);
    browser.set_search_text("meshes 007");
    REQUIRE(browser.visible().size() == 1);
    CHECK(browser.visible()[0].display_name == "mesh_007");
    browser.set_search_text("");
    browser.set_kind_enabled(AssetKind::Mesh, false);
    browser.set_kind_enabled(AssetKind::Texture, false);
    CHECK(browser.visible().size() == static_cast<std::size_t>(kPerKind));
}

TEST_CASE("Selection follows the catalog: kept while listed, cleared when it leaves",
          "[editor][asset_browser]") {
    AssetCatalog catalog = sample_catalog();
    AssetBrowser browser;
    browser.refresh(catalog);
    const AssetId sphere = catalog.find_path("sphere.glb")->id;

    SECTION("only a listed asset can be selected") {
        CHECK_FALSE(browser.select(AssetId::generate()));
        CHECK_FALSE(browser.selected().has_value());
        REQUIRE(browser.select(sphere));
        REQUIRE(browser.selected_item() != nullptr);
        CHECK(browser.selected_item()->display_name == "sphere");
    }
    SECTION("a filter that hides the selection does not drop it") {
        REQUIRE(browser.select(sphere));
        browser.set_kind_enabled(AssetKind::Mesh, false);
        CHECK(browser.selected() == sphere);
        CHECK(browser.visible().size() == 2);
    }
    SECTION("a refresh keeps a selection that is still cataloged and the filter") {
        REQUIRE(browser.select(sphere));
        browser.set_search_text("rock");
        const AssetId added = AssetId::generate();
        REQUIRE(catalog.add(added, "Textures/extra.png", AssetKind::Texture));
        CHECK(browser.refresh(catalog));
        CHECK(browser.selected() == sphere);
        CHECK(browser.search_text() == "rock");
        CHECK(browser.total() == 5);
    }
    SECTION("a refresh without a catalog change rebuilds nothing") {
        CHECK_FALSE(browser.refresh(catalog));
        browser.reset();
        CHECK(browser.refresh(catalog));
    }
    SECTION("a rescan that removes the selected asset clears the selection") {
        REQUIRE(browser.select(sphere));
        AssetCatalog rescanned;
        REQUIRE(rescanned.add(AssetId::generate(), "Models/Tree/Tree.gltf", AssetKind::Mesh));
        catalog.replace(std::move(rescanned));
        CHECK(browser.refresh(catalog));
        CHECK_FALSE(browser.selected().has_value());
        CHECK(browser.selected_item() == nullptr);
        CHECK(browser.total() == 1);
    }
}

TEST_CASE("An environment is the fourth kind: listed, named by its stem and filterable",
          "[editor][asset_browser][environment]") {
    AssetCatalog catalog = sample_catalog();
    REQUIRE(catalog.add(AssetId::generate(), "Environments/kloppenheim_06_puresky_1k.hdr",
                        AssetKind::Environment));
    AssetBrowser browser;
    REQUIRE(browser.refresh(catalog));

    CHECK(asset_display_name("Environments/kloppenheim_06_puresky_1k.hdr",
                             AssetKind::Environment) == "kloppenheim_06_puresky_1k");
    // The new kind is shown by default, like the others.
    CHECK(browser.kind_filter().environment);
    CHECK(browser.total() == 5);
    CHECK(names_of(browser).front() == "kloppenheim_06_puresky_1k");

    SECTION("only environments") {
        for (const AssetKind kind : {AssetKind::Mesh, AssetKind::Material, AssetKind::Texture}) {
            browser.set_kind_enabled(kind, false);
        }
        CHECK(names_of(browser) == std::vector<std::string>{"kloppenheim_06_puresky_1k"});
        CHECK(browser.visible()[0].kind == AssetKind::Environment);
    }
    SECTION("everything but environments") {
        browser.set_kind_enabled(AssetKind::Environment, false);
        CHECK(browser.visible().size() == 4);
        CHECK(browser.total() == 5);
    }
    SECTION("the search reaches the path of an environment") {
        browser.set_search_text("environments cloud");
        CHECK(browser.visible().empty());
        browser.set_search_text("environments puresky");
        CHECK(browser.visible().size() == 1);
    }
}
