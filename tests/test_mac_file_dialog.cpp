// The Mac file dialogs (spec 0047 R4, 0047:T010). The rules are pure. The hidden [gui] case opens
// real panels on a real window and needs a user session: aurore_platform_tests "[gui]". What only
// a user can do in a panel (pick a file, answer the overwrite question) is a manual check with
// mac_platform_demo.

#include <aurore/core/utf8.hpp>
#include <aurore/platform/file_dialog.hpp>
#include <aurore/platform/input.hpp>
#include <aurore/platform/window.hpp>

#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <vector>

#include "file_dialog_rules.hpp"
#include "mac_dialog_driver.hpp"
#include "test_scratch.hpp"

using namespace aurore::platform;
using aurore::test::DialogObservation;

TEST_CASE("A Mac file dialog filter follows the Windows wildcards", "[platform][file_dialog]") {
    CHECK(mac::matches_filter("*.glb;*.gltf", "Courtyard.gltf"));
    CHECK(mac::matches_filter("*.glb;*.gltf", "COURTYARD.GLB"));
    CHECK_FALSE(mac::matches_filter("*.glb;*.gltf", "courtyard.glb.txt"));
    CHECK_FALSE(mac::matches_filter("*.glb", "glb"));
    CHECK(mac::matches_filter("*.scene.json", "\u00E9t\u00E9.scene.json"));
    CHECK_FALSE(mac::matches_filter("*.scene.json", "sky.json"));
    CHECK(mac::matches_filter("*.*", "README"));
    CHECK(mac::matches_filter("*.txt;*.*", ".hidden"));
    CHECK(mac::matches_filter("README", "readme"));
}

TEST_CASE("A saved name gets the default extension only when it has none",
          "[platform][file_dialog]") {
    CHECK(mac::with_default_extension("level", "json") == "level.json");
    CHECK(mac::with_default_extension("level", "scene.json") == "level.scene.json");
    CHECK(mac::with_default_extension("level.json", "json") == "level.json");
    CHECK(mac::with_default_extension("level.v2", "json") == "level.v2");
    CHECK(mac::with_default_extension("\u00E9t\u00E9", "json") == "\u00E9t\u00E9.json");
    CHECK(mac::with_default_extension("level", "") == "level");
    CHECK(mac::with_default_extension("", "json").empty());
}

TEST_CASE("A saved path keeps each accent with its letter", "[platform][file_dialog]") {
    namespace fs = std::filesystem;
    const auto path = [](const char* text) { return aurore::core::path_from_utf8(text); };
    const fs::path& root = aurore::test::process_scratch_root();
    const fs::path folder = root / path("sc\u00E8nes d'\u00E9t\u00E9");
    fs::create_directories(folder);

    // What the panel returns: a letter, then its accent.
    const fs::path panel = root / path("sce\u0300nes d'e\u0301te\u0301");
    CHECK(mac::composed_path(panel / path("fore\u0302t.json")) == folder / path("for\u00EAt.json"));
    std::ofstream(folder / path("for\u00EAt.json")) << "{}";
    CHECK(mac::composed_path(panel / path("fore\u0302t.json")) == folder / path("for\u00EAt.json"));
    CHECK(mac::composed_path(folder / "\u65E5\u672C.json") == folder / "\u65E5\u672C.json");

    // A folder that cannot be reached that way: nothing is changed.
    const fs::path missing = root / path("absente\u0301") / "a.json";
    CHECK(mac::composed_path(missing) == missing);
}

TEST_CASE("Without a native window a file dialog returns nothing", "[platform][file_dialog]") {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    InputSystem input;
    const auto window = Window::create({.width = 100, .height = 100}, input);
    CHECK_FALSE(open_file_dialog(*window, "Open", {}, {}).has_value());
    CHECK_FALSE(save_file_dialog(*window, "Save", {}, {}, "a.json").has_value());
}

TEST_CASE("Real Mac file dialogs block, show their arguments and cancel", "[.][gui]") {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "cocoa");
    InputSystem input;
    const auto window = Window::create({.width = 640, .height = 480}, input);
    const auto pump = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            input.begin_frame();
            window->pump_events();
            SDL_Delay(10);
        }
    };
    pump(30);
    REQUIRE(window->has_focus());

    // An accent and a space in the folder. weakly_canonical: /var is a link to /private/var.
    const std::filesystem::path folder =
        std::filesystem::weakly_canonical(aurore::test::process_scratch_root() /
                                          aurore::core::path_from_utf8("dossier \u00E9t\u00E9"));
    std::filesystem::create_directories(folder);
    const std::filesystem::path before = std::filesystem::current_path();
    const std::vector<FileFilter> filters = {{.name = "Scenes", .pattern = "*.scene.json"},
                                             {.name = "All files", .pattern = "*.*"}};
    DialogObservation seen;

    SECTION("open, cancelled during a capture") {
        const Extent size = window->pixel_size();
        window->capture_cursor(0, 0, size.width, size.height);
        REQUIRE(window->cursor_captured());
        bool focused = true;
        aurore::test::cancel_next_dialog(seen, [&] { focused = window->has_focus(); });
        CHECK_FALSE(open_file_dialog(*window, "Load Scene", filters, folder).has_value());
        CHECK(seen.seen);
        CHECK(seen.sheet);
        CHECK(seen.message == "Load Scene");
        CHECK(std::filesystem::equivalent(aurore::core::path_from_utf8(seen.directory), folder));
        CHECK(seen.filter_menu_items == 2);
        CHECK_FALSE(focused);
        pump(1);
        CHECK_FALSE(window->cursor_captured());
        pump(30);
        CHECK(window->has_focus());
        CHECK_FALSE(window->should_close());
    }

    SECTION("save, cancelled, with a default name that tries to change the folder") {
        aurore::test::cancel_next_dialog(seen);
        CHECK_FALSE(save_file_dialog(*window, "Save", filters, folder, "../other/sky.scene.json"));
        CHECK(seen.name == "sky.scene.json");
        CHECK(std::filesystem::equivalent(aurore::core::path_from_utf8(seen.directory), folder));
    }

    SECTION("the question about replacing a file") {
        const std::filesystem::path file =
            folder / aurore::core::path_from_utf8("\u00E9t\u00E9.scene.json");
        for (const bool replace : {false, true, false}) {
            std::string message;
            aurore::test::answer_next_alert(replace ? "Replace" : "Cancel", message);
            CHECK(mac::confirm_replace(*window, file) == replace);
            CHECK(message.contains("\u00E9t\u00E9.scene.json"));
            pump(30);
            CHECK(window->has_focus());
        }
    }

    SECTION("a dialog can follow another at once") {
        std::string message;
        aurore::test::answer_next_alert("Cancel", message);
        CHECK_FALSE(mac::confirm_replace(*window, folder / "level.scene.json"));
        aurore::test::cancel_next_dialog(seen);
        CHECK_FALSE(save_file_dialog(*window, "Save", filters, folder, "level.scene.json"));
        CHECK(seen.sheet);
        CHECK(seen.name == "level.scene.json");
    }

    SECTION("a missing folder leaves the choice to the system") {
        aurore::test::cancel_next_dialog(seen);
        CHECK_FALSE(open_file_dialog(*window, "Open", {}, folder / "missing").has_value());
        CHECK(seen.seen);
        CHECK(seen.filter_menu_items == 0);
    }

    SECTION("a hidden parent gets a dialog of its own") {
        REQUIRE(SDL_HideWindow(SDL_GetKeyboardFocus()));
        pump(5);
        aurore::test::cancel_next_dialog(seen);
        CHECK_FALSE(open_file_dialog(*window, "Open", filters, folder).has_value());
        CHECK(seen.seen);
        CHECK_FALSE(seen.sheet);
    }
    CHECK(std::filesystem::current_path() == before);
}
