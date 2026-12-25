#pragma once

// The life of the interface: one context, one frame at a time, all on the main thread.

#include <cstdint>
#include <filesystem>

#include "layout.hpp"

namespace aurore::editor::kit {

// `layout_file` keeps the arrangement of the windows; null keeps nothing. It must outlive the
// context. `fonts` is as in load_fonts().
void create_context(const char* layout_file, const std::filesystem::path& fonts);
void destroy_context();

// After the platform's own frame.
void begin_frame();
// Ends the content: the UI renderer can draw it.
void end_frame();

// While blocked the interface sees no pointer and no key. Buttons that are held are let go.
void block_input(bool blocked);

using DockNode = std::uint32_t;
enum class Side : std::uint8_t { Left, Right, Up, Down };

// A line across the bottom of the window; call it before dock_space().
Scope status_bar();
// The area between the menu bar and the status bar where windows dock; call it before the windows.
DockNode dock_space();
// Replaces the arrangement in `space`. False, and nothing changes, while the window has no size.
// Then split and dock, and end.
bool begin_arrangement(DockNode space);
// Takes `fraction` of `node` at `side` as a new node; `node` becomes the rest.
DockNode split(DockNode& node, Side side, float fraction);
void dock(const char* window, DockNode node);
// Puts the tab of `window` in front, where the last one docked would be.
void select_tab(DockNode node, const char* window);
void end_arrangement(DockNode space);

} // namespace aurore::editor::kit
