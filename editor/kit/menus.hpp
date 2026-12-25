#pragma once

// The menu bar, menus and popups.

#include "layout.hpp"

namespace aurore::editor::kit {

// The bar at the top of the editor's window. Call it before dock_space().
Scope menu_bar();
// A menu of the bar, or inside another menu.
Scope menu(const char* label, bool enabled = true);

struct MenuItemOptions {
    const char* shortcut = nullptr;
    bool checked = false;
    bool enabled = true;
};

// Returns whether it was chosen.
bool menu_item(const char* label, const MenuItemOptions& options = {});

// A menu at the pointer, opened by open_popup() with the same id in the same id scope.
void open_popup(const char* id);
Scope popup(const char* id);
// Closes the popup whose content is being drawn.
void close_popup();
// A question in the middle of the window, opened by open_popup(): nothing behind it reacts.
Scope modal(const char* id);
// Opened by open_popup() in the upper middle of the window, over everything. A click beside it
// closes it.
Scope overlay(const char* id);
// A menu that a right click on the last widget opens.
Scope context_menu();

// Whether any menu or popup is open, or Escape closed one this frame: it takes Escape and the
// shortcuts.
[[nodiscard]] bool popup_open();

} // namespace aurore::editor::kit
