// 0051:T005: the table of the editor's keys, for both systems on any host.

#include <catch2/catch_test_macros.hpp>
#include <span>
#include <string>
#include <utility>

#include "../editor/command_registry.hpp"
#include "../editor/keymap.hpp"
#include "../editor/menu_bar.hpp"

using namespace aurore::editor;
using aurore::platform::InputSystem;
using aurore::platform::Key;

namespace {

bool can_meet(const KeyBinding& a, const KeyBinding& b) {
    const bool places = a.context == KeyContext::Anywhere || b.context == KeyContext::Anywhere ||
                        a.context == b.context;
    const bool modes = a.mode == KeyMode::Always || b.mode == KeyMode::Always || a.mode == b.mode;
    return places && modes;
}

} // namespace

TEST_CASE("no chord has two commands in one place", "[editor][keymap]") {
    for (const KeySystem system : {KeySystem::Windows, KeySystem::Mac}) {
        const std::span<const KeyBinding> keys = keymap(system);
        for (std::size_t i = 0; i < keys.size(); ++i) {
            for (std::size_t j = i + 1; j < keys.size(); ++j) {
                CAPTURE(chord_text(keys[i].chord, system), command_name(keys[i].command),
                        command_name(keys[j].command));
                CHECK_FALSE((keys[i].chord == keys[j].chord && can_meet(keys[i], keys[j])));
            }
        }
    }
}

TEST_CASE("every command of the key table exists and its menu shows its keys", "[editor][keymap]") {
    CommandRegistry registry;
    register_menu_commands(registry, [] { return MenuState{}; }, MenuOperations{});
    for (const KeySystem system : {KeySystem::Windows, KeySystem::Mac}) {
        for (const KeyBinding& binding : keymap(system)) {
            CAPTURE(command_name(binding.command));
            CHECK(registry.find(command_name(binding.command)) != nullptr);
            CHECK_FALSE(menu_shortcut(binding.command, system).empty());
        }
    }
    CHECK(menu_shortcut(MenuCommand::ResetLayout).empty());
    CHECK(menu_shortcut(MenuCommand::ToggleSnap).empty()); // the held key is not one of the table
    CHECK(with_shortcut("Reset", MenuCommand::ResetLayout) == "Reset");
}

TEST_CASE("the menus say Cmd on a Mac and Ctrl on Windows", "[editor][keymap]") {
    struct Text {
        MenuCommand command;
        const char* windows;
        const char* mac;
    };
    using enum MenuCommand;
    for (const Text& text : {Text{NewScene, "Ctrl+N", "Cmd+N"},
                             {LoadScene, "Ctrl+O", "Cmd+O"},
                             {SaveScene, "Ctrl+S", "Cmd+S"},
                             {SaveSceneAs, "Ctrl+Shift+S", "Cmd+Shift+S"},
                             {Quit, "Alt+F4", "Cmd+Q"},
                             {Undo, "Ctrl+Z", "Cmd+Z"},
                             {Redo, "Ctrl+Y", "Cmd+Shift+Z"},
                             {Duplicate, "Ctrl+D", "Cmd+D"},
                             {Delete, "Delete", "Delete"},
                             {Rename, "F2", "Return"},
                             {FrameSelected, "F", "F"},
                             {ToolSelect, "Q", "Q"},
                             {ToolMove, "W", "W"},
                             {ToolRotate, "E", "E"},
                             {ToolScale, "R", "R"},
                             {ToggleLocalAxes, "X", "X"},
                             {CommandPalette, "Ctrl+Shift+P", "Cmd+Shift+P"},
                             {Play, "Ctrl+P", "Cmd+P"},
                             {Stop, "Ctrl+P", "Cmd+P"}}) {
        CHECK(menu_shortcut(text.command, KeySystem::Windows) == text.windows);
        CHECK(menu_shortcut(text.command, KeySystem::Mac) == text.mac);
    }
}

TEST_CASE("a binding acts in its place and its mode only", "[editor][keymap]") {
    using enum KeyContext;
    const KeyBinding anywhere{};
    CHECK(binding_applies(anywhere, Anywhere, false));
    CHECK(binding_applies(anywhere, Hierarchy, true));
    const KeyBinding in_view{.context = View};
    CHECK(binding_applies(in_view, View, false));
    CHECK_FALSE(binding_applies(in_view, Hierarchy, false));
    CHECK_FALSE(binding_applies(in_view, Anywhere, false));
    const KeyBinding playing{.mode = KeyMode::Playing};
    CHECK(binding_applies(playing, View, true));
    CHECK_FALSE(binding_applies(playing, View, false));
    const KeyBinding editing{.mode = KeyMode::Editing};
    CHECK_FALSE(binding_applies(editing, View, true));
    const KeyBinding by_system{.by_system = true};
    CHECK_FALSE(binding_applies(by_system, Anywhere, false));
}

TEST_CASE("while Play holds the mouse only its own shortcut is a command", "[editor][keymap]") {
    const bool mac = kKeySystem == KeySystem::Mac;
    const Key command = mac ? Key::Command : Key::Control;
    InputSystem input;
    const auto press = [&input](Key key) {
        input.begin_frame();
        input.on_key_event(key, true);
        return captured_command(input.state());
    };
    for (const Key key : {Key::P, Key::W, Key::S, Key::D, Key::Escape}) {
        CHECK_FALSE(press(key).has_value());
    }
    input.begin_frame();
    input.on_key_event(Key::P, false);
    CHECK_FALSE(press(command).has_value());
    CHECK_FALSE(press(Key::A).has_value());
    CHECK(press(Key::P) == MenuCommand::Stop);
    // Held, not pressed again: once.
    input.begin_frame();
    CHECK_FALSE(captured_command(input.state()).has_value());

    // The modifier of the other system does nothing.
    InputSystem other;
    other.begin_frame();
    other.on_key_event(mac ? Key::Control : Key::Command, true);
    other.on_key_event(Key::P, true);
    CHECK_FALSE(captured_command(other.state()).has_value());
}
