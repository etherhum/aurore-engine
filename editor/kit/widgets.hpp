#pragma once

// The widgets of the panels (ADR-0054), called each frame inside a window. A `label` also
// identifies its widget: what follows "##" is part of the identity and not shown. A widget that
// edits a value returns whether it changed; input.hpp tells when the edit begins and ends.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>

#include "layout.hpp"
#include "style.hpp"

namespace aurore::editor::kit {

// Text, shown as it is ("##" and "%" have no meaning).
void text(std::string_view text);
void text(std::string_view text, Color color);
void text_muted(std::string_view text);
// One line of text in at most `width`; what is cut ends in "..." and its tooltip has all of it.
void text_within(float width, std::string_view text, Color color);
// Text that continues on the next lines instead of being cut.
void paragraph(std::string_view text, Color color);
// An explanation beside the widgets: a muted paragraph.
void hint(std::string_view text);
// Appears when the pointer rests on the last widget.
void tooltip(std::string_view text);

struct ButtonOptions {
    const char* icon = nullptr; // of icons.hpp, before the label
    const char* tooltip = nullptr;
    bool enabled = true;
    bool active = false; // drawn with the accent: a mode that is on
    bool flat = false;   // no background until hovered: bars
};

// With nothing before "##" only the icon shows. Returns whether it was clicked.
bool button(const char* label, const ButtonOptions& options = {});
// `mixed`, here and below: what is edited together differs, so a dash stands for the value.
bool checkbox(const char* label, bool& value, bool mixed = false);
// One of several, side by side and on the next line where the room ends.
bool choice(const char* id, std::span<const char* const> names, std::size_t& chosen);

struct Limits {
    float min = 0.0F;
    float max = 0.0F;
};

struct NumberOptions {
    float speed = 0.01F;                         // of drag: the change per unit the pointer moves
    std::optional<Limits> limits = std::nullopt; // typed values too
    int decimals = 3;
    const char* unit = "";
    bool logarithmic = false;    // finer near zero
    bool keep_precision = false; // a drag does not round to the decimals shown
    unsigned mixed = 0;          // bit i for the number i
};

// A number changed by dragging, or typed after a double click or a click with Ctrl (Cmd).
bool drag(const char* label, float& value, const NumberOptions& options = {});
bool drag3(const char* label, std::span<float, 3> values, const NumberOptions& options = {});
// A number shown as a part of its range; `limits` is needed.
bool slider(const char* label, float& value, const NumberOptions& options);
bool slider(const char* label, std::uint32_t& value, std::uint32_t min, std::uint32_t max);
bool number(const char* label, std::uint32_t& value);

// Edits the zero-terminated UTF-8 text in `buffer`; `hint` shows while it is empty.
bool text_field(const char* label, std::span<char> buffer, const char* hint = "");

// In the place of a value that differs among what is edited together.
inline constexpr const char* kMixed = "\xE2\x80\x94";

// A list that opens under the field that shows `current`; its content is options.
Scope combo(const char* label, std::string_view current);
// One line of an open combo; `text` is shown as it is. Returns whether it was chosen.
bool option(std::string_view text, bool selected = false);

struct ResultRowOptions {
    std::string_view right; // muted, at the end of the row
    bool current = false;   // the one that Enter takes
    bool enabled = true;    // else dimmed, and a click does nothing
    bool reveal = false;    // scrolls the list to it
};

// A row of a list that a search fills; `text` is shown as it is. Returns whether it was clicked.
bool result_row(const char* id, std::string_view text, const ResultRowOptions& options = {});

enum class ColorNumbers : std::uint8_t {
    Bytes, // 0 to 255
    Unit,  // 0 to 1
    Hdr,   // 0 and above
};

// Edits a linear colour of three or four channels. The numbers are the linear values; the swatch
// and its picker show the colour as the display does. Returns whether `channels` changed.
bool color_edit(const char* label, std::span<float> channels, ColorNumbers numbers, bool picker,
                bool mixed = false);

// The header of a part of a panel, open at first. Returns whether to draw what follows it.
bool section(const char* label);
// A header inside a section; its content is indented.
Scope tree(const char* label, bool open_at_first = true);

struct TreeRowOptions {
    bool selected = false;
    bool main = true;  // of the selected rows, the one that the editor shows
    bool leaf = false; // has nothing to open
};

// A row of a tree of things: `text` is shown as it is, and only the arrow opens the row. The scope
// holds the rows below it.
Scope tree_row(const char* id, std::string_view text, const TreeRowOptions& options = {});

struct Column {
    const char* name = "";
    float width = 0.0F; // 0 shares the room with the other such columns, by weight
    float weight = 1.0F;
};

// A table that scrolls under its header; its content is table_rows().
Scope table(const char* id, std::span<const Column> columns);
// Calls `draw` with each row in view, in its first cell.
void table_rows(std::size_t count, float height, const std::function<void(std::size_t)>& draw);
// Makes the whole row a widget, in its first cell; what follows is drawn over it. Returns whether
// it was clicked.
bool table_row(bool selected, float height);
void next_cell();

// An image of the UI renderer's registry (ui::ImageToken).
void image(std::uint64_t token, Vec2 size);

// A card over what the current window drew, such as the timings on the view.
void card(const Rect& rect);

} // namespace aurore::editor::kit
