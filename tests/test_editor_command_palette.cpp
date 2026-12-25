// 0051:T011 (spec R8): the command palette, from the keyboard alone.

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <imgui.h>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../editor/command_palette.hpp"
#include "../editor/keymap.hpp"
#include "../editor/keys.hpp"
#include "../editor/kit/frame.hpp"
#include "../editor/kit/layout.hpp"
#include "../editor/menu_bar.hpp"

namespace editor = aurore::editor;
namespace kit = editor::kit;
using editor::CommandResult;
using editor::MenuCommand;

namespace {

// ImGui swaps Ctrl and Cmd itself on a Mac: this is Cmd there.
#ifdef __APPLE__
constexpr ImGuiKey kCommand = ImGuiMod_Super;
#else
constexpr ImGuiKey kCommand = ImGuiMod_Ctrl;
#endif

// The menu's commands and two others, over an empty window. Nothing is selected.
struct Desk {
    editor::CommandRegistry commands;
    editor::CommandPalette palette;
    std::vector<std::string> ran;
    std::optional<MenuCommand> key_command;
    bool playing = false;

    Desk() {
        const auto note = [this](const char* name) {
            return [this, name] {
                ran.emplace_back(name);
                return CommandResult::success();
            };
        };
        editor::MenuOperations operations;
        operations.undo = note("undo");
        operations.duplicate = note("duplicate");
        operations.select_all = note("select_all");
        operations.toggle_assets_panel = note("assets");
        operations.stop = note("stop");
        operations.open_palette = [this] {
            palette.open();
            return CommandResult::success();
        };
        editor::register_menu_commands(
            commands, [this] { return editor::MenuState{.can_undo = true, .playing = playing}; },
            std::move(operations));
        const auto nothing = [](const nlohmann::json&) { return CommandResult::success(); };
        commands.add(
            {.spec = {.name = "entity.get",
                      .label = "Get Entity",
                      .description = "",
                      .arguments = {{.name = "guid", .required = true, .description = ""}}},
             .disabled_reason = {},
             .execute = nothing});
        commands.add({.spec = {.name = "camera.set",
                               .label = "Set Camera",
                               .description = "",
                               .arguments = {{.name = "yaw", .description = ""}}},
                      .disabled_reason = {},
                      .execute = nothing});

        kit::create_context(nullptr, AURORE_EDITOR_FONTS_DIR);
        ImGuiIO& io = ImGui::GetIO();
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = ImVec2(1200.0F, 800.0F);
        io.DeltaTime = 1.0F / 60.0F;
        frame();
        frame();
    }
    ~Desk() {
        kit::destroy_context();
    }
    Desk(const Desk&) = delete;
    Desk& operator=(const Desk&) = delete;
    Desk(Desk&&) = delete;
    Desk& operator=(Desk&&) = delete;

    // In the order of the editor's frame.
    void frame(ImVec2 pointer = {5.0F, 5.0F}, bool down = false) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(pointer.x, pointer.y);
        io.AddMouseButtonEvent(0, down);
        kit::begin_frame();
        {
            const kit::Scope window = kit::window("Behind");
        }
        key_command = editor::pressed_command(playing);
        if (key_command) {
            static_cast<void>(commands.run(command_name(*key_command)));
        }
        if (const auto chosen = palette.draw(commands)) {
            CHECK(commands.run(*chosen).ok());
        }
        kit::end_frame();
    }
    void press(ImGuiKey key) {
        ImGui::GetIO().AddKeyEvent(key, true);
        frame();
        ImGui::GetIO().AddKeyEvent(key, false);
        frame();
        frame();
    }
    void open() {
        ImGuiIO& io = ImGui::GetIO();
        io.AddKeyEvent(kCommand, true);
        io.AddKeyEvent(ImGuiMod_Shift, true);
        press(ImGuiKey_P);
        io.AddKeyEvent(kCommand, false);
        io.AddKeyEvent(ImGuiMod_Shift, false);
        frame();
    }
    void type(const char* text) {
        ImGui::GetIO().AddInputCharactersUTF8(text);
        frame();
        frame();
    }
    static bool shown() {
        return ImGui::IsPopupOpen(nullptr,
                                  ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    }
};

} // namespace

TEST_CASE("the palette lists what needs no argument and filters it by words", "[editor][palette]") {
    Desk desk;
    const auto names = [&](const char* query) {
        std::string found;
        for (const editor::PaletteEntry& entry : editor::palette_entries(desk.commands, query)) {
            found += entry.name + " ";
        }
        return found;
    };
    CHECK(names("entity get").empty()); // needs a GUID
    CHECK(names("camera") == "camera.set ");
    CHECK(names("palette").empty()); // itself
    CHECK(names("SCENE save") == "file.save_scene file.save_scene_as ");
    CHECK(names("toggle assets") == "view.toggle_assets_panel ");
    // The menu's commands but the palette, and camera.set.
    CHECK(editor::palette_entries(desk.commands, "").size() == desk.commands.list().size() - 2);

    const editor::PaletteEntry undo = editor::palette_entries(desk.commands, "undo").front();
    CHECK(undo.label == "Edit: Undo");
    CHECK(undo.shortcut == editor::menu_shortcut(MenuCommand::Undo));
    CHECK_FALSE(undo.disabled_reason);
    const editor::PaletteEntry duplicate =
        editor::palette_entries(desk.commands, "duplicate").front();
    CHECK(duplicate.disabled_reason == "no entity is selected");
}

TEST_CASE("the keyboard alone opens the palette, filters, runs and closes",
          "[editor][ui][palette]") {
    Desk desk;
    desk.open();
    REQUIRE(Desk::shown());
    CHECK(ImGui::GetIO().WantTextInput);
    desk.type("undo");
    desk.press(ImGuiKey_Enter);
    CHECK(desk.ran == std::vector<std::string>{"undo"});
    CHECK_FALSE(Desk::shown());

    // The arrows go around the list, and the next opening starts with an empty search.
    desk.open();
    desk.type("edit");
    const auto entries = editor::palette_entries(desk.commands, "edit");
    const auto select_all =
        std::ranges::find(entries, "edit.select_all", &editor::PaletteEntry::name);
    for (auto i = entries.begin(); i != select_all; ++i) {
        desk.press(ImGuiKey_DownArrow);
    }
    desk.press(ImGuiKey_DownArrow);
    desk.press(ImGuiKey_UpArrow);
    desk.press(ImGuiKey_Enter);
    CHECK(desk.ran.back() == "select_all");
    CHECK(desk.ran.size() == 2);
}

TEST_CASE("a disabled command keeps the palette open and does not run", "[editor][ui][palette]") {
    Desk desk;
    desk.open();
    desk.type("duplicate");
    desk.press(ImGuiKey_Enter);
    CHECK(desk.ran.empty());
    REQUIRE(Desk::shown());
    // The search has the keyboard again, after its last letter.
    for (int i = 0; i < 9; ++i) {
        desk.press(ImGuiKey_Backspace);
    }
    desk.type("undo");
    desk.press(ImGuiKey_Enter);
    CHECK(desk.ran == std::vector<std::string>{"undo"});
}

TEST_CASE("Escape and a click beside it close the palette and do nothing else",
          "[editor][ui][palette]") {
    Desk desk;
    desk.playing = true; // Escape would stop Play
    desk.open();
    REQUIRE(Desk::shown());
    desk.press(ImGuiKey_Escape);
    CHECK_FALSE(Desk::shown());
    CHECK(desk.ran.empty());
    desk.press(ImGuiKey_Escape);
    CHECK(desk.ran == std::vector<std::string>{"stop"});

    desk.open();
    REQUIRE(Desk::shown());
    desk.frame({5.0F, 700.0F});
    desk.frame({5.0F, 700.0F}, true);
    desk.frame({5.0F, 700.0F});
    desk.frame({5.0F, 700.0F});
    CHECK_FALSE(Desk::shown());
    CHECK(desk.ran.size() == 1);
}

TEST_CASE("a click on a row of the palette runs it once", "[editor][ui][palette]") {
    Desk desk;
    desk.open();
    desk.type("assets");
    for (float y = 120.0F; y < 300.0F && desk.ran.empty(); y += 6.0F) {
        desk.frame({600.0F, y});
        desk.frame({600.0F, y}, true);
        desk.frame({600.0F, y});
        desk.frame({600.0F, y});
        REQUIRE((Desk::shown() || !desk.ran.empty()));
    }
    CHECK(desk.ran == std::vector<std::string>{"assets"});
    CHECK_FALSE(Desk::shown());
}
