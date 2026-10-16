#include <aurore/assets/project.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <filesystem>
#include <string>
#include <vector>

#include "project_test_support.hpp"

using aurore::assets::kProjectAssetsDirName;
using aurore::assets::kProjectDescriptorName;
using aurore::assets::load_project;
using aurore::test::TempDir;
using aurore::test::write_project;
using aurore::test::write_text_file;
using Catch::Matchers::ContainsSubstring;

TEST_CASE("load_project reads the descriptor and exposes absolute root and Assets folder",
          "[assets][project]") {
    const TempDir dir("aurore_project_ok_");
    write_project(dir.root, "My Game");

    const auto project = load_project(dir.root);
    CHECK(project.name == "My Game");
    CHECK(project.root.is_absolute());
    CHECK(project.assets_dir() == project.root / kProjectAssetsDirName);
    CHECK(std::filesystem::is_directory(project.assets_dir()));
}

TEST_CASE("load_project gives the same project with and without a trailing separator",
          "[assets][project]") {
    const TempDir dir("aurore_project_slash_");
    write_project(dir.root);

    const auto plain = load_project(dir.root);
    const auto with_slash = load_project(
        dir.root.string() + std::string(1, std::filesystem::path::preferred_separator));
    CHECK(with_slash.root == plain.root);
    CHECK(with_slash.assets_dir() == plain.assets_dir());
}

TEST_CASE("load_project rejects every invalid project with the folder and the cause",
          "[assets][project]") {
    struct Case {
        std::string descriptor; // written to aurore.project.json
        std::string expected;   // substring of the error
    };
    const std::vector<Case> cases = {
        {"{ not json", "not valid JSON"},
        {"[1, 2]", "must be a JSON object"},
        {R"({"name": "x"})", "format_version must be an integer"},
        {R"({"format_version": "1", "name": "x"})", "format_version must be an integer"},
        {R"({"format_version": 2, "name": "x"})", "unsupported project format_version 2"},
        {R"({"format_version": 1})", "name must be a string"},
        {R"({"format_version": 1, "name": 7})", "name must be a string"},
    };
    for (const Case& c : cases) {
        INFO("descriptor: " << c.descriptor);
        const TempDir dir("aurore_project_bad_");
        std::filesystem::create_directories(dir.root / kProjectAssetsDirName);
        write_text_file(dir.root / kProjectDescriptorName, c.descriptor);
        REQUIRE_THROWS_WITH(load_project(dir.root),
                            ContainsSubstring(c.expected) &&
                                ContainsSubstring(dir.root.filename().string()));
    }
}

TEST_CASE("load_project rejects a missing folder, descriptor or Assets directory without creating "
          "anything",
          "[assets][project]") {
    const TempDir dir("aurore_project_missing_");

    SECTION("folder does not exist") {
        const auto missing = dir.root / "nope";
        REQUIRE_THROWS_WITH(load_project(missing), ContainsSubstring("does not exist"));
        CHECK_FALSE(std::filesystem::exists(missing));
    }
    SECTION("folder is not a project") {
        REQUIRE_THROWS_WITH(load_project(dir.root), ContainsSubstring("not an Aurore project"));
        CHECK(std::filesystem::is_empty(dir.root));
    }
    SECTION("Assets directory is missing") {
        write_text_file(dir.root / kProjectDescriptorName, R"({"format_version": 1, "name": "x"})");
        REQUIRE_THROWS_WITH(load_project(dir.root), ContainsSubstring("Assets/ directory"));
        CHECK_FALSE(std::filesystem::exists(dir.root / kProjectAssetsDirName));
    }
}

TEST_CASE("The committed default Sandbox project is a valid project with its Assets folder",
          "[assets][project]") {
    const auto project = load_project(AURORE_DEFAULT_PROJECT_DIR);
    CHECK(project.name == "Sandbox");
    CHECK(std::filesystem::is_regular_file(project.assets_dir() / "sphere.glb"));
}
