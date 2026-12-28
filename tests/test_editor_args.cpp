#include <aurore/assets/project.hpp>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

#include "../editor/editor_args.hpp"
#include "../editor/scenario.hpp"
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

TEST_CASE("Scenario mode owns the log and fixes the clock and viewport", "[editor][args]") {
    const auto parse = [](std::vector<std::string> args) { return parse_editor_args(args); };
    const auto options = parse({"--scenario", "run.json", "--out=output"});
    CHECK_FALSE(options.automation);
    CHECK(options.log_file == std::filesystem::path("output") / "editor.log");
    CHECK(options.frames.fixed_step == 1.0 / 60.0);
    CHECK(options.frames.render_size == aurore::editor::RenderSize{1920, 1080});
    CHECK_THROWS(parse({"--out", "dir"}));
    CHECK_THROWS(parse({"--scenario", "file"}));
    CHECK_THROWS(parse({"--scenario", "file", "--out", "dir", "--automation"}));
    CHECK_THROWS(parse({"--scenario", "file", "--out", "dir", "--log-file", "other"}));
}

TEST_CASE("Scenario fills gaps with neutral actions and derives jump edges", "[editor][scenario]") {
    const TempDir dir("scenario");
    const auto load = [&](const std::string& text) {
        const auto file = dir.root / "scenario.json";
        aurore::test::write_text_file(file, text);
        return aurore::editor::load_scenario(file, dir.root);
    };
    const auto scenario = load(R"([
        {"frame":0,"commands":[{"name":"play.play"}],"input":{"jump":true,"move":[0,1]}},
        {"frame":1,"input":{"jump":true,"look":[2,-1],"run":true}},
        {"frame":3,"capture":true,"capture_window":true,"heatmap":true,"cover":true}
    ])");
    const auto& frames = scenario.frames;
    REQUIRE(frames.size() == 4);
    REQUIRE(frames[0].commands.size() == 1);
    CHECK(frames[0].commands.front().name == "play.play");
    CHECK(frames[0].actions.jump.pressed);
    CHECK(frames[0].actions.move.y == 1);
    CHECK_FALSE(frames[1].actions.jump.pressed);
    CHECK(frames[1].actions.look.x == 2);
    CHECK(frames[1].actions.run);
    CHECK_FALSE(frames[2].actions.run);
    CHECK(frames[2].actions.jump.released);
    CHECK(frames[2].actions.look.x == 0);
    CHECK(frames[3].capture);
    CHECK(frames[3].capture_window);
    CHECK_FALSE(frames[2].capture_window);
    CHECK(frames[3].heatmap);
    CHECK_FALSE(frames[2].heatmap);
    CHECK(frames[3].cover);
    CHECK_FALSE(frames[2].cover);
    for (const auto* invalid :
         {R"([])", R"([{"frame":-1}])", R"([{"frame":36000}])", R"([{"frame":1},{"frame":1}])",
          R"([{"frame":1,"input":{"move":[1,1]}}])",
          R"([{"frame":0,"commands":[{"name":"file.load_scene"}]}])",
          R"([{"frame":0,"commands":[{"name":"file.quit"}]}])",
          R"([{"frame":0,"commands":[{"name":"editor.capture","args":{"path":"a.png"}}]}])",
          R"([{"frame":0,"captrue":true}])"}) {
        CHECK_THROWS(load(invalid));
    }
}

TEST_CASE("No arguments means the default project", "[editor][args]") {
    CHECK_FALSE(parse_editor_args({}).project_dir.has_value());
}

TEST_CASE("Frame overrides are optional and independent of paths and automation",
          "[editor][args]") {
    const auto defaults = parse_editor_args({});
    CHECK_FALSE(defaults.frames.fixed_step);
    CHECK_FALSE(defaults.frames.render_size);

    const std::vector<std::string> freeze = {"--fixed-step=0", "--scene",   "a.json",
                                             "--render-size",  "1920x1080", "--no-automation"};
    const auto frozen = parse_editor_args(freeze);
    CHECK_FALSE(frozen.automation);
    CHECK(frozen.scene == std::filesystem::path("a.json"));
    REQUIRE(frozen.frames.fixed_step.has_value());
    CHECK(*frozen.frames.fixed_step == 0.0);
    REQUIRE(frozen.frames.render_size.has_value());
    CHECK(frozen.frames.render_size->width == 1920);
    CHECK(frozen.frames.render_size->height == 1080);

    const std::vector<std::string> memory = {"--transient-memory", "clobbered"};
    CHECK(parse_editor_args(memory).frames.transient_memory ==
          aurore::render_graph::TransientMode::Clobbered);
    const std::vector<std::string> queue = {"--async-compute=off"};
    CHECK(parse_editor_args(queue).frames.async_compute == false);
    const std::vector<std::string> size = {"--render-size=1x4096"};
    const auto sized = parse_editor_args(size);
    CHECK_FALSE(sized.frames.fixed_step);
    REQUIRE(sized.frames.render_size.has_value());
    CHECK(sized.frames.render_size->width == 1);
    CHECK(sized.frames.render_size->height == 4096);

    const std::vector<std::string> step = {"--fixed-step", "0.25"};
    const auto stepped = parse_editor_args(step);
    CHECK_FALSE(stepped.frames.render_size);
    REQUIRE(stepped.frames.fixed_step.has_value());
    CHECK(*stepped.frames.fixed_step == 0.25);
}

TEST_CASE("Invalid frame options are rejected before editor startup", "[editor][args]") {
    const std::vector<std::vector<std::string>> invalid = {
        {"--fixed-step"},
        {"--fixed-step="},
        {"--fixed-step", "--no-automation"},
        {"--scene", "--fixed-step=0"},
        {"--fixed-step", "0", "--fixed-step=0.1"},
        {"--fixed-step=-0.1"},
        {"--fixed-step=0.25001"},
        {"--fixed-step=nan"},
        {"--fixed-step=inf"},
        {"--fixed-step=0.1s"},
        {"--fixed-step=1e9999"},
        {"--render-size"},
        {"--async-compute"},
        {"--async-compute=yes"},
        {"--transient-memory"},
        {"--transient-memory=shared"},
        {"--transient-memory=pooled", "--transient-memory=pooled"},
        {"--render-size="},
        {"--render-size", "--fixed-step", "0"},
        {"--render-size=2x3", "--render-size", "2x3"},
        {"--render-size=1280"},
        {"--render-size=x2"},
        {"--render-size=2x"},
        {"--render-size=0x1"},
        {"--render-size=1x0"},
        {"--render-size=-1x2"},
        {"--render-size=1x2x3"},
        {"--render-size=4097x1"},
        {"--render-size=1x4097"},
        {"--render-size=1x2.5"},
        {"--render-size=5x1234567890123456789"},
    };
    for (const auto& args : invalid) {
        CAPTURE(args);
        CHECK_THROWS_AS(parse_editor_args(args), std::invalid_argument);
    }
}

TEST_CASE("Automation defaults on and can be switched independently of paths", "[editor][args]") {
    CHECK(parse_editor_args({}).automation);
    const std::vector<std::string> enabled = {"--automation"};
    CHECK(parse_editor_args(enabled).automation);
    const std::vector<std::string> disabled = {"--project=proj", "--no-automation", "--scene",
                                               "a.json"};
    const auto parsed = parse_editor_args(disabled);
    CHECK_FALSE(parsed.automation);
    CHECK(parsed.scene == std::filesystem::path("a.json"));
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
    CHECK(message_of({"--no-automation", "--automation"}).contains("only once"));
    CHECK(message_of({"--automation", "--no-automation"}).contains("only once"));
    CHECK(message_of({"--automation", "--automation"}).contains("only once"));
    CHECK(message_of({"--no-automation", "--no-automation"}).contains("only once"));
    CHECK(message_of({"--automation=false"}).contains("unknown argument"));
    CHECK(message_of({"--log-file", "--no-automation"}).contains("needs a log file"));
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

TEST_CASE("The log level flag takes a level name and refuses anything else", "[editor][args]") {
    using aurore::core::LogLevel;
    CHECK_FALSE(parse_editor_args(std::vector<std::string>{}).log_level.has_value());
    CHECK(parse_editor_args(std::vector<std::string>{"--log-level", "debug"}).log_level ==
          LogLevel::Debug);
    CHECK(parse_editor_args(std::vector<std::string>{"--log-level=warning"}).log_level ==
          LogLevel::Warn);
    CHECK_THROWS_AS(parse_editor_args(std::vector<std::string>{"--log-level", "loud"}),
                    std::invalid_argument);
    CHECK_THROWS_AS(parse_editor_args(std::vector<std::string>{"--log-level"}),
                    std::invalid_argument);
    CHECK_THROWS_AS(
        parse_editor_args(std::vector<std::string>{"--log-level=info", "--log-level=debug"}),
        std::invalid_argument);
}
