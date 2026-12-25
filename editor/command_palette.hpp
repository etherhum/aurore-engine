#pragma once

// The command palette (0051:T011, spec 0051 R8): finds a command of the registry by words and runs
// it from the keyboard.

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "command_registry.hpp"

namespace aurore::editor {

struct PaletteEntry {
    std::string name;  // in the registry
    std::string label; // "Edit: Undo"
    std::string description;
    std::string shortcut; // empty without one
    std::optional<std::string> disabled_reason;
};

// The commands that need no argument and match every word of `query` (search_matches), in the order
// of the registry; the palette's own is left out.
[[nodiscard]] std::vector<PaletteEntry> palette_entries(const CommandRegistry& commands,
                                                        std::string_view query);

class CommandPalette {
public:
    // From the next draw on, with an empty search.
    void open() noexcept {
        opening_ = true;
    }
    // Draws the palette while it is open. Returns the name of the command that the user chose; the
    // palette is closed then. The arrow keys move, Enter chooses, Escape or a click beside it
    // closes. A command that cannot run shows why and cannot be chosen.
    [[nodiscard]] std::optional<std::string> draw(const CommandRegistry& commands);

private:
    bool opening_ = false;
    std::array<char, 128> query_{};
    std::string last_query_;
    std::size_t current_ = 0; // of the entries
};

} // namespace aurore::editor
