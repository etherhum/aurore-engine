#pragma once

// The first widgets of our own (ADR-0054, 0051:T002). Called each frame inside a window, like
// ImGui's; the rest of the panels follows in 0051:T003.

#include <cstdint>
#include <span>

#include "style.hpp"

namespace aurore::editor::kit {

struct Rect {
    float min_x = 0.0F;
    float min_y = 0.0F;
    float max_x = 0.0F;
    float max_y = 0.0F;
};

struct ButtonOptions {
    const char* icon = nullptr; // of icons.hpp, before the label
    const char* tooltip = nullptr;
    bool enabled = true;
    bool active = false; // drawn with the accent: a mode that is on
    bool flat = false;   // no background until hovered: bars
};

// `label` identifies the button as in ImGui ("Text##id"); with nothing before "##" only the icon
// shows. Returns whether it was clicked.
bool button(const char* label, const ButtonOptions& options = {});

// A card over what the current window drew, such as the timings on the view.
void card(const Rect& rect);

// The background, border and soft shadow of the popup, menu or tooltip that just began. Call it
// before its content.
void popup_background();

// Between the two, the row of a tree or list has the colours of the selection.
void begin_selected_row();
void end_selected_row();

enum class ColorNumbers : std::uint8_t {
    Bytes, // 0 to 255
    Unit,  // 0 to 1
    Hdr,   // 0 and above
};

// Edits a linear colour of three or four channels. The numbers are the linear values; the swatch
// and its picker show the colour as the display does. Returns whether `channels` changed.
bool color_edit(const char* label, std::span<float> channels, ColorNumbers numbers, bool picker);

} // namespace aurore::editor::kit
