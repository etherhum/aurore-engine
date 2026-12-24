#pragma once

// The look of the editor (ADR-0054, 0051:T002): every colour, size and font size of the interface,
// in one place. The headers of this library show no ImGui type, so that what is below the widgets
// can change without a change of the panels.

#include <array>
#include <cstdint>

namespace aurore::editor::kit {

// sRGB with straight alpha.
struct Color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    [[nodiscard]] constexpr Color with_alpha(std::uint8_t alpha) const {
        return {.r = r, .g = g, .b = b, .a = alpha};
    }
    friend constexpr bool operator==(const Color&, const Color&) = default;
};

// 0xRRGGBB, as design tools write it.
[[nodiscard]] constexpr Color rgb(std::uint32_t value) {
    return {.r = static_cast<std::uint8_t>(value >> 16U),
            .g = static_cast<std::uint8_t>(value >> 8U),
            .b = static_cast<std::uint8_t>(value)};
}

struct Style {
    // Surfaces, from the back to the front.
    Color window; // behind the panels: menu bar, tab bars, gaps
    Color panel;
    Color popup;
    Color field; // where a value is typed or dragged
    Color field_hovered;
    Color field_active;
    Color control; // buttons and section headers
    Color control_hovered;
    Color control_active;
    Color border;
    Color shadow;

    Color text;
    Color text_muted;
    Color accent; // the selection, the active tool, a set value
    Color accent_hovered;
    Color on_accent; // text and icons on the accent
    Color good;
    Color warning;
    Color bad;

    // In display units (points).
    float font_size; // the height of a line of text
    float radius;    // of controls
    float panel_radius;
    float padding; // inside panels and popups
    float control_padding_x;
    float control_padding_y;
    float spacing_x;
    float spacing_y;
    float shadow_size;

    float transition; // seconds for a widget to take another look: hovered, on
};

[[nodiscard]] const Style& style();

// `share` of the way from `from` to `to`.
[[nodiscard]] Color mix(Color from, Color to, float share);

// Gives the style to the current ImGui context. Once, after its creation.
void apply_style();

// A colour as an attachment is cleared with: linear, from 0 to 1.
[[nodiscard]] std::array<float, 4> linear(Color color);

} // namespace aurore::editor::kit
