#pragma once

// The editor's keys (0051:T005, ADR-0054): one fixed table gives each chord its command, and the
// menus and tooltips their texts. ImGui-free and CPU-tested; keys.hpp reads the keyboard with it.

#include <aurore/platform/input.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "kit/input.hpp"
#include "menu_bar.hpp"

namespace aurore::editor {

// Whose keys and key names: a Mac says Cmd where Windows says Ctrl.
enum class KeySystem : std::uint8_t { Windows, Mac };
#ifdef __APPLE__
inline constexpr KeySystem kKeySystem = KeySystem::Mac;
#else
inline constexpr KeySystem kKeySystem = KeySystem::Windows;
#endif

// Where the keyboard must be: Delete removes an entity from the view or the Hierarchy, never while
// another window has the focus.
enum class KeyContext : std::uint8_t { Anywhere, View, Hierarchy };
// Paused counts as playing.
enum class KeyMode : std::uint8_t { Always, Editing, Playing };

struct Chord {
    kit::Key key = kit::Key::A;
    kit::Modifiers modifiers;

    friend bool operator==(const Chord&, const Chord&) = default;
};

struct KeyBinding {
    Chord chord{};
    MenuCommand command = MenuCommand::Undo;
    KeyContext context = KeyContext::Anywhere;
    KeyMode mode = KeyMode::Always;
    // The system itself acts on it (it closes the window): it is here for the menu's text.
    bool by_system = false;
    // Also while Play holds the mouse, when no other key reaches the editor (ADR-0027 section 6).
    bool while_captured = false;
};

// Of the bindings of one command, the first is the one that the texts show.
[[nodiscard]] std::span<const KeyBinding> keymap(KeySystem system = kKeySystem);

// Whether the binding acts with the keyboard in `focus` (Anywhere: in no window that has its own
// keys).
[[nodiscard]] bool binding_applies(const KeyBinding& binding, KeyContext focus,
                                   bool playing) noexcept;

// "Cmd" or "Ctrl": held, it also makes the handles snap.
[[nodiscard]] std::string modifier_text(KeySystem system = kKeySystem);
// "Cmd+Shift+Z", "Ctrl+Y", "F2".
[[nodiscard]] std::string chord_text(const Chord& chord, KeySystem system = kKeySystem);
// The keys of `command` for its menu item; empty when it has none.
[[nodiscard]] std::string menu_shortcut(MenuCommand command, KeySystem system = kKeySystem);
// "Undo (Ctrl+Z)", or `text` alone.
[[nodiscard]] std::string with_shortcut(std::string text, MenuCommand command);

// The command of the chord pressed while Play holds the mouse. ImGui gets no keys then, so it comes
// from the platform's (Alt and Shift are not tracked there and do not count). Escape is not in it:
// it gives the mouse back (PlayMouseCapture).
[[nodiscard]] std::optional<MenuCommand> captured_command(const platform::InputState& input);

} // namespace aurore::editor
