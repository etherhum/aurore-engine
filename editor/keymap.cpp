#include "keymap.hpp"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>
#include <vector>

namespace aurore::editor {

namespace {

using kit::Key;
using enum MenuCommand;

constexpr Chord plain(Key key) {
    return {.key = key, .modifiers = {}};
}
constexpr Chord command(Key key) {
    return {.key = key, .modifiers = {.command = true}};
}
constexpr Chord command_shift(Key key) {
    return {.key = key, .modifiers = {.command = true, .shift = true}};
}

constexpr std::array kWindowsKeys = {
    KeyBinding{
        .chord = {.key = Key::F4, .modifiers = {.alt = true}}, .command = Quit, .by_system = true},
    KeyBinding{.chord = command(Key::Y), .command = Redo},
    KeyBinding{.chord = command_shift(Key::Z), .command = Redo},
    KeyBinding{.chord = plain(Key::F2), .command = Rename, .context = KeyContext::Hierarchy},
};

// The key that a Mac calls Delete is Backspace elsewhere, and Return renames in its Finder.
constexpr std::array kMacKeys = {
    KeyBinding{.chord = command(Key::Q), .command = Quit, .by_system = true},
    KeyBinding{.chord = command_shift(Key::Z), .command = Redo},
    KeyBinding{.chord = command(Key::Y), .command = Redo},
    KeyBinding{.chord = plain(Key::Backspace), .command = Delete, .context = KeyContext::Hierarchy},
    KeyBinding{.chord = plain(Key::Backspace), .command = Delete, .context = KeyContext::View},
    KeyBinding{.chord = plain(Key::Enter), .command = Rename, .context = KeyContext::Hierarchy},
    KeyBinding{.chord = plain(Key::F2), .command = Rename, .context = KeyContext::Hierarchy},
};

constexpr std::array kSharedKeys = {
    KeyBinding{.chord = command(Key::N), .command = NewScene},
    KeyBinding{.chord = command(Key::O), .command = LoadScene},
    KeyBinding{.chord = command(Key::S), .command = SaveScene},
    KeyBinding{.chord = command_shift(Key::S), .command = SaveSceneAs},
    KeyBinding{.chord = command(Key::Z), .command = Undo},
    KeyBinding{.chord = command(Key::D), .command = Duplicate},
    KeyBinding{.chord = plain(Key::Delete), .command = Delete, .context = KeyContext::Hierarchy},
    KeyBinding{.chord = plain(Key::Delete), .command = Delete, .context = KeyContext::View},
    KeyBinding{.chord = plain(Key::F2), .command = Rename, .context = KeyContext::View},
    KeyBinding{.chord = command(Key::A), .command = SelectAll},
    KeyBinding{.chord = plain(Key::F), .command = FrameSelected},
    KeyBinding{.chord = plain(Key::Q), .command = ToolSelect},
    KeyBinding{.chord = plain(Key::W), .command = ToolMove},
    KeyBinding{.chord = plain(Key::E), .command = ToolRotate},
    KeyBinding{.chord = plain(Key::R), .command = ToolScale},
    KeyBinding{.chord = plain(Key::X), .command = ToggleLocalAxes},
    KeyBinding{.chord = command_shift(Key::P), .command = CommandPalette},
    KeyBinding{.chord = command(Key::P), .command = Play, .mode = KeyMode::Editing},
    KeyBinding{.chord = command(Key::P),
               .command = Stop,
               .mode = KeyMode::Playing,
               .while_captured = true},
    KeyBinding{.chord = plain(Key::Escape), .command = Stop, .mode = KeyMode::Playing},
};

std::vector<KeyBinding> joined(std::span<const KeyBinding> own) {
    std::vector<KeyBinding> all(own.begin(), own.end());
    all.insert(all.end(), kSharedKeys.begin(), kSharedKeys.end());
    return all;
}

std::string key_text(Key key, KeySystem system) {
    const bool mac = system == KeySystem::Mac;
    switch (key) {
    case Key::Enter:
        return mac ? "Return" : "Enter";
    case Key::Escape:
        return "Esc";
    case Key::Backspace:
        return mac ? "Delete" : "Backspace";
    case Key::Delete:
        return mac ? "Fn+Delete" : "Delete";
    case Key::F2:
        return "F2";
    case Key::F4:
        return "F4";
    case Key::Up:
        return "Up";
    case Key::Down:
        return "Down";
    default:
        return {static_cast<char>('A' + std::to_underlying(key))};
    }
}

// The platform tracks the few keys that the engine needs.
std::optional<platform::Key> platform_key(Key key) {
    return key == Key::P ? std::optional(platform::Key::P) : std::nullopt;
}

} // namespace

std::span<const KeyBinding> keymap(KeySystem system) {
    static const std::vector<KeyBinding> windows = joined(kWindowsKeys);
    static const std::vector<KeyBinding> mac = joined(kMacKeys);
    return system == KeySystem::Mac ? mac : windows;
}

bool binding_applies(const KeyBinding& binding, KeyContext focus, bool playing) noexcept {
    return !binding.by_system &&
           (binding.context == KeyContext::Anywhere || binding.context == focus) &&
           (binding.mode == KeyMode::Always || (binding.mode == KeyMode::Playing) == playing);
}

std::string modifier_text(KeySystem system) {
    return system == KeySystem::Mac ? "Cmd" : "Ctrl";
}

std::string chord_text(const Chord& chord, KeySystem system) {
    std::string text;
    if (chord.modifiers.command) {
        text += modifier_text(system) + "+";
    }
    if (chord.modifiers.alt) {
        text += system == KeySystem::Mac ? "Option+" : "Alt+";
    }
    if (chord.modifiers.shift) {
        text += "Shift+";
    }
    return text + key_text(chord.key, system);
}

std::string menu_shortcut(MenuCommand command, KeySystem system) {
    const std::span<const KeyBinding> bindings = keymap(system);
    const auto found = std::ranges::find(bindings, command, &KeyBinding::command);
    return found == bindings.end() ? std::string() : chord_text(found->chord, system);
}

std::string with_shortcut(std::string text, MenuCommand command) {
    if (const std::string keys = menu_shortcut(command); !keys.empty()) {
        text += " (" + keys + ")";
    }
    return text;
}

std::optional<MenuCommand> captured_command(const platform::InputState& input) {
    constexpr platform::Key kCommandKey =
        kKeySystem == KeySystem::Mac ? platform::Key::Command : platform::Key::Control;
    for (const KeyBinding& binding : keymap()) {
        const std::optional<platform::Key> key = platform_key(binding.chord.key);
        if (binding.while_captured && key && input.was_pressed(*key) &&
            input.is_down(kCommandKey) == binding.chord.modifiers.command) {
            return binding.command;
        }
    }
    return std::nullopt;
}

} // namespace aurore::editor
