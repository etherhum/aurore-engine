#include <aurore/assets/project.hpp>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

#include "../editor/editor_args.hpp"
#include "project_test_support.hpp"

using aurore::editor::default_scene_folder;
using aurore::editor::default_scene_path;
using aurore::editor::ensure_default_scene_folder;
using aurore::editor::parse_editor_args;
using aurore::test::TempDir;

namespace {

aurore::assets::Project project_at(const std::filesystem::path& root) {
    return aurore::assets::Project{.root = root, .name = "T"};
}

} // namespace

TEST_CASE("No arguments means the default project", "[editor][args]") {
    CHECK_FALSE(parse_editor_args({}).project_dir.has_value());
}

TEST_CASE("The project folder follows the project flag as the next argument or after '='",
          "[editor][args]") {
    const std::vector<std::string> separate = {"--project", "C:\\games\\My Project"};
    const auto a = parse_editor_args(separate);
    REQUIRE(a.project_dir.has_value());
    CHECK(*a.project_dir == std::filesystem::path("C:\\games\\My Project"));

    const std::vector<std::string> joined = {"--project=relative/dir"};
    const auto b = parse_editor_args(joined);
    REQUIRE(b.project_dir.has_value());
    CHECK(*b.project_dir == std::filesystem::path("relative/dir"));
}

TEST_CASE("A non-ASCII project folder survives parsing losslessly", "[editor][args]") {
    const std::string utf8 = "projects/caf\xc3\xa9/\xe3\x82\xb7\xe3\x83\xbc\xe3\x83\xb3";
    const std::vector<std::string> args = {"--project", utf8};
    const auto parsed = parse_editor_args(args);
    REQUIRE(parsed.project_dir.has_value());
    const std::u8string back = parsed.project_dir->generic_u8string();
    CHECK(std::string(back.begin(), back.end()) == utf8);
}

TEST_CASE("Bad arguments are refused with a message naming the problem", "[editor][args]") {
    const auto message_of = [](const std::vector<std::string>& args) -> std::string {
        try {
            static_cast<void>(parse_editor_args(args));
        } catch (const std::invalid_argument& ex) {
            return ex.what();
        }
        return {};
    };

    CHECK(message_of({"--project"}).contains("needs a project folder"));
    CHECK(message_of({"--project="}).contains("needs a project folder"));
    CHECK(message_of({"--project", "a", "--project", "b"}).contains("more than once"));
    CHECK(message_of({"--projects", "a"}).contains("unknown argument '--projects'"));
    CHECK(message_of({"scene.json"}).contains("unknown argument 'scene.json'"));
}

TEST_CASE("The scene and log file flags take their value like the project flag", "[editor][args]") {
    const std::vector<std::string> args = {"--scene", "levels/one.json", "--project=proj",
                                           "--log-file=C:\\logs\\editor.log"};
    const auto parsed = parse_editor_args(args);
    REQUIRE(parsed.scene.has_value());
    CHECK(*parsed.scene == std::filesystem::path("levels/one.json"));
    REQUIRE(parsed.log_file.has_value());
    CHECK(*parsed.log_file == std::filesystem::path("C:\\logs\\editor.log"));
    REQUIRE(parsed.project_dir.has_value());
    CHECK(*parsed.project_dir == std::filesystem::path("proj"));

    const auto none = parse_editor_args({});
    CHECK_FALSE(none.scene.has_value());
    CHECK_FALSE(none.log_file.has_value());
}

TEST_CASE("Bad scene and log file flags are refused", "[editor][args]") {
    const auto message_of = [](std::vector<std::string> args) -> std::string {
        try {
            static_cast<void>(parse_editor_args(args));
        } catch (const std::invalid_argument& ex) {
            return ex.what();
        }
        return {};
    };
    CHECK(message_of({"--scene"}) == "--scene needs a scene file");
    CHECK(message_of({"--scene="}) == "--scene needs a scene file");
    CHECK(message_of({"--log-file"}) == "--log-file needs a log file");
    CHECK(message_of({"--scene", "a.json", "--scene=b.json"}) ==
          "--scene was given more than once");
    CHECK(message_of({"--log-file=a", "--log-file", "b"}) == "--log-file was given more than once");
    CHECK(message_of({"--scenes=a"}) == "unknown argument '--scenes=a'");
}

TEST_CASE("The default scene lives in <project>/Assets/Scenes", "[editor][args]") {
    const auto project = project_at("proj");
    CHECK(default_scene_folder(project) == std::filesystem::path("proj/Assets/Scenes"));
    CHECK(default_scene_path(project) ==
          std::filesystem::path("proj/Assets/Scenes/editor_scene.json"));
}

TEST_CASE("Saving into the default scene folder creates it; any other folder is left alone",
          "[editor][args]") {
    TempDir dir{"aurore_editor_scenes_"};
    aurore::test::write_project(dir.root);
    const auto project = project_at(dir.root);
    const std::filesystem::path scenes = default_scene_folder(project);
    REQUIRE_FALSE(std::filesystem::exists(scenes));

    // A path elsewhere (a typo, another project) must fail to save rather than create folders.
    ensure_default_scene_folder(project, dir.root / "Assets" / "Typo" / "a.json");
    ensure_default_scene_folder(project, dir.root / "Elsewhere" / "a.json");
    CHECK_FALSE(std::filesystem::exists(dir.root / "Assets" / "Typo"));
    CHECK_FALSE(std::filesystem::exists(dir.root / "Elsewhere"));
    CHECK_FALSE(std::filesystem::exists(scenes));

    // The default location (also spelled with redundant segments) is created.
    ensure_default_scene_folder(project, dir.root / "Assets" / "." / "Scenes" / "level.json");
    CHECK(std::filesystem::is_directory(scenes));

    // Already there: nothing to do, nothing thrown.
    CHECK_NOTHROW(ensure_default_scene_folder(project, default_scene_path(project)));
}

TEST_CASE("A '..' spelling of the default scene folder is the same folder", "[editor][args]") {
    TempDir dir{"aurore_editor_scenes_dots_"};
    aurore::test::write_project(dir.root);
    const auto project = project_at(dir.root);

    ensure_default_scene_folder(project, dir.root / "Assets" / "Typo" / ".." / "Scenes" / "a.json");

    CHECK(std::filesystem::is_directory(default_scene_folder(project)));
    CHECK_FALSE(std::filesystem::exists(dir.root / "Assets" / "Typo")); // never walked into
}
