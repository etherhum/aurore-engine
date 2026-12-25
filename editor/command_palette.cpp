#include "command_palette.hpp"

#include <algorithm>
#include <cctype>

#include "asset_browser.hpp"
#include "keymap.hpp"
#include "kit/input.hpp"
#include "kit/menus.hpp"
#include "kit/widgets.hpp"

namespace aurore::editor {

namespace {

constexpr const char* kPopup = "command_palette";
constexpr float kWidth = 560.0F;
constexpr float kRows = 12.5F; // the half row shows that the list goes on

// "Edit: Undo" of "edit.undo": the labels alone are those of a menu, such as "Assets".
std::string full_label(const CommandSpec& spec) {
    std::string group = spec.name.substr(0, spec.name.find('.'));
    if (group.size() == spec.name.size()) {
        return spec.label;
    }
    group.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(group.front())));
    return group + ": " + spec.label;
}

} // namespace

std::vector<PaletteEntry> palette_entries(const CommandRegistry& commands, std::string_view query) {
    std::vector<PaletteEntry> entries;
    for (const CommandSpec* const spec : commands.list()) {
        const std::optional<MenuCommand> command = menu_command_named(spec->name);
        if (command == MenuCommand::CommandPalette ||
            std::ranges::any_of(spec->arguments, &CommandArgument::required)) {
            continue;
        }
        std::string label = full_label(*spec);
        if (!search_matches(label + " " + spec->name, query)) {
            continue;
        }
        entries.push_back({.name = spec->name,
                           .label = std::move(label),
                           .description = spec->description,
                           .shortcut = command ? menu_shortcut(*command) : std::string(),
                           .disabled_reason = commands.disabled_reason(spec->name)});
    }
    return entries;
}

std::optional<std::string> CommandPalette::draw(const CommandRegistry& commands) {
    const bool opened = opening_;
    if (opening_) {
        opening_ = false;
        query_.fill('\0');
        last_query_.clear();
        current_ = 0;
        kit::open_popup(kPopup);
    }
    const kit::Scope popup = kit::overlay(kPopup);
    if (!popup) {
        return std::nullopt;
    }

    // The search keeps the keyboard: Enter on a command that cannot run and a click take it away.
    if (opened || !kit::any_item_active()) {
        kit::focus_next();
    }
    kit::next_width(kWidth);
    kit::text_field("##search", query_, "Find a command");
    bool moved = false;
    if (last_query_ != query_.data()) {
        last_query_ = query_.data();
        current_ = 0;
        moved = true;
    }

    const std::vector<PaletteEntry> entries = palette_entries(commands, last_query_);
    if (!entries.empty()) {
        current_ = std::min(current_, entries.size() - 1);
        if (kit::key_pressed(kit::Key::Down, true)) {
            current_ = (current_ + 1) % entries.size();
            moved = true;
        }
        if (kit::key_pressed(kit::Key::Up, true)) {
            current_ = (current_ + entries.size() - 1) % entries.size();
            moved = true;
        }
    }

    const PaletteEntry* chosen = nullptr;
    if (const kit::Scope list = kit::child("list", {.x = kWidth, .y = kit::line_pitch() * kRows})) {
        for (std::size_t i = 0; i < entries.size(); ++i) {
            const PaletteEntry& entry = entries[i];
            const bool current = i == current_;
            const bool enabled = !entry.disabled_reason.has_value();
            if (kit::result_row(entry.name.c_str(), entry.label,
                                {.right = enabled ? entry.shortcut : *entry.disabled_reason,
                                 .current = current,
                                 .enabled = enabled,
                                 .reveal = current && moved})) {
                chosen = &entry;
            }
        }
        if (entries.empty()) {
            kit::text_muted("No command matches.");
        }
    }
    kit::separator();
    kit::text_within(kWidth, entries.empty() ? std::string_view() : entries[current_].description,
                     kit::style().text_muted);

    if (!entries.empty() && kit::key_pressed(kit::Key::Enter) &&
        !entries[current_].disabled_reason) {
        chosen = &entries[current_];
    }
    if (chosen != nullptr || kit::key_pressed(kit::Key::Escape)) {
        kit::close_popup();
    }
    return chosen != nullptr ? std::optional(chosen->name) : std::nullopt;
}

} // namespace aurore::editor
