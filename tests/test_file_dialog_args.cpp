#include <aurore/platform/file_dialog.hpp>

#include <catch2/catch_test_macros.hpp>
#include <vector>

using aurore::platform::default_extension;
using aurore::platform::FileFilter;
using aurore::platform::leaf_file_name;
using aurore::platform::usable_filters;

TEST_CASE("usable_filters drops filters the OS dialog cannot show", "[platform][file_dialog]") {
    const std::vector<FileFilter> filters = {
        {.name = "", .pattern = "*.glb"},       // no label
        {.name = "   ", .pattern = "*.glb"},    // blank label
        {.name = "Empty", .pattern = ""},       // no pattern
        {.name = "Blank", .pattern = " ; ;\t"}, // only separators/blanks
        {.name = "glTF models", .pattern = "*.glb;*.gltf"},
    };

    const auto usable = usable_filters(filters);

    REQUIRE(usable.size() == 1);
    CHECK(usable[0].name == "glTF models");
    CHECK(usable[0].pattern == "*.glb;*.gltf");
}

TEST_CASE("usable_filters normalizes patterns and keeps order", "[platform][file_dialog]") {
    const std::vector<FileFilter> filters = {
        {.name = "Scenes", .pattern = " *.scene.json ;; *.json;"},
        {.name = "All files", .pattern = "*.*"},
    };

    const auto usable = usable_filters(filters);

    REQUIRE(usable.size() == 2);
    CHECK(usable[0].name == "Scenes");
    CHECK(usable[0].pattern == "*.scene.json;*.json");
    CHECK(usable[1].name == "All files");
    CHECK(usable[1].pattern == "*.*");
}

TEST_CASE("usable_filters of nothing is nothing", "[platform][file_dialog]") {
    CHECK(usable_filters({}).empty());
}

TEST_CASE("default_extension is the first concrete extension of the first usable filter",
          "[platform][file_dialog]") {
    SECTION("first pattern of the first filter") {
        const std::vector<FileFilter> filters = {{.name = "glTF", .pattern = "*.glb;*.gltf"}};
        CHECK(default_extension(filters) == "glb");
    }
    SECTION("compound extension is kept whole") {
        const std::vector<FileFilter> filters = {{.name = "Scenes", .pattern = "*.scene.json"}};
        CHECK(default_extension(filters) == "scene.json");
    }
    SECTION("wildcard patterns are skipped inside the first filter") {
        const std::vector<FileFilter> filters = {{.name = "Mixed", .pattern = "*.*;*.txt"}};
        CHECK(default_extension(filters) == "txt");
    }
    SECTION("an all-files first filter gives no extension even if a later one has one") {
        const std::vector<FileFilter> filters = {{.name = "All", .pattern = "*.*"},
                                                 {.name = "Text", .pattern = "*.txt"}};
        CHECK(default_extension(filters).empty());
    }
    SECTION("unusable leading filters are ignored") {
        const std::vector<FileFilter> filters = {{.name = "", .pattern = "*.bad"},
                                                 {.name = "Text", .pattern = "*.txt"}};
        CHECK(default_extension(filters) == "txt");
    }
    SECTION("no filter, no extension") {
        CHECK(default_extension({}).empty());
    }
    SECTION("a pattern that is not a *.ext glob gives none") {
        const std::vector<FileFilter> filters = {
            {.name = "Readme", .pattern = "README"},
        };
        CHECK(default_extension(filters).empty());
        const std::vector<FileFilter> bare = {{.name = "Dot", .pattern = "*."}};
        CHECK(default_extension(bare).empty());
    }
}

TEST_CASE("leaf_file_name never lets a default name change the dialog folder",
          "[platform][file_dialog]") {
    CHECK(leaf_file_name("scene.json") == "scene.json");
    CHECK(leaf_file_name("C:\\data\\scene.json") == "scene.json");
    CHECK(leaf_file_name("a/b/scene.json") == "scene.json");
    CHECK(leaf_file_name("mixed\\and/scene.json") == "scene.json");
    CHECK(leaf_file_name("dir/").empty());
    CHECK(leaf_file_name("").empty());
}
