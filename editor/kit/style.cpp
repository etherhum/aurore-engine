#include "style.hpp"

#include <cmath>
#include <imgui.h>

namespace aurore::editor::kit {

namespace {

// Chosen by the human on 2026-12-24 from captures of the editor (0051:T002): true black behind
// panels that are barely raised, for OLED displays, with an orange accent, square and dense.
constexpr Style kStyle{
    .window = rgb(0x000000),
    .panel = rgb(0x0B0B0B),
    .popup = rgb(0x141414),
    .field = rgb(0x000000),
    .field_hovered = rgb(0x101010),
    .field_active = rgb(0x000000),
    .control = rgb(0x1F1F1F),
    .control_hovered = rgb(0x2D2D2D),
    .control_active = rgb(0x161616),
    .border = rgb(0x2A2A2A),
    .shadow = rgb(0x000000).with_alpha(200),
    .text = rgb(0xDCDCDC),
    .text_muted = rgb(0x8C8C8C),
    .accent = rgb(0xF08A24),
    .accent_hovered = rgb(0xFFA145),
    .on_accent = rgb(0x1A0E02),
    .good = rgb(0x6CC070),
    .warning = rgb(0xF2D44A),
    .bad = rgb(0xEA5F55),
    .font_size = 15.0F,
    .radius = 2.0F,
    .panel_radius = 3.0F,
    .padding = 8.0F,
    .control_padding_x = 7.0F,
    .control_padding_y = 3.0F,
    .spacing_x = 6.0F,
    .spacing_y = 4.0F,
    .shadow_size = 10.0F,
    .transition = 0.1F,
};

ImVec4 vec(Color color) {
    return ImGui::ColorConvertU32ToFloat4(IM_COL32(color.r, color.g, color.b, color.a));
}

} // namespace

const Style& style() {
    return kStyle;
}

Color mix(Color from, Color to, float share) {
    const auto channel = [share](std::uint8_t a, std::uint8_t b) {
        return static_cast<std::uint8_t>(
            std::lround(std::lerp(static_cast<float>(a), static_cast<float>(b), share)));
    };
    return {.r = channel(from.r, to.r),
            .g = channel(from.g, to.g),
            .b = channel(from.b, to.b),
            .a = channel(from.a, to.a)};
}

void apply_style() {
    const Style& from = style();
    ImGuiStyle& to = ImGui::GetStyle();
    to.FontSizeBase = from.font_size;
    to.WindowPadding = {from.padding, from.padding};
    to.FramePadding = {from.control_padding_x, from.control_padding_y};
    to.ItemSpacing = {from.spacing_x, from.spacing_y};
    to.ItemInnerSpacing = {from.spacing_x * 0.75F, from.spacing_y * 0.75F};
    to.CellPadding = {from.spacing_x * 0.75F, from.spacing_y * 0.5F};
    to.IndentSpacing = from.font_size;
    to.ScrollbarSize = 11.0F;
    to.GrabMinSize = 10.0F;
    to.WindowRounding = from.panel_radius;
    to.ChildRounding = from.radius;
    to.PopupRounding = from.panel_radius;
    to.FrameRounding = from.radius;
    to.GrabRounding = from.radius;
    to.TabRounding = from.radius;
    to.ScrollbarRounding = to.ScrollbarSize * 0.5F;
    to.WindowBorderSize = 1.0F;
    to.PopupBorderSize = 1.0F;
    to.FrameBorderSize = 0.0F;
    to.DisabledAlpha = 0.45F;
    to.TabBarBorderSize = 0.0F;
    to.TabBarOverlineSize = 2.0F;
    to.DockingSeparatorSize = 4.0F;
    to.WindowMenuButtonPosition = ImGuiDir_None;
    to.SeparatorTextBorderSize = 1.0F;

    const auto set = [&to](ImGuiCol slot, Color color) { to.Colors[slot] = vec(color); };
    const Color none = from.panel.with_alpha(0);
    set(ImGuiCol_Text, from.text);
    set(ImGuiCol_TextDisabled, from.text_muted);
    set(ImGuiCol_WindowBg, from.panel);
    set(ImGuiCol_ChildBg, none);
    set(ImGuiCol_PopupBg, from.popup);
    set(ImGuiCol_Border, from.border);
    set(ImGuiCol_BorderShadow, none);
    set(ImGuiCol_FrameBg, from.field);
    set(ImGuiCol_FrameBgHovered, from.field_hovered);
    set(ImGuiCol_FrameBgActive, from.field_active);
    set(ImGuiCol_TitleBg, from.window);
    set(ImGuiCol_TitleBgActive, from.window);
    set(ImGuiCol_TitleBgCollapsed, from.window);
    set(ImGuiCol_MenuBarBg, from.window);
    set(ImGuiCol_ScrollbarBg, none);
    set(ImGuiCol_ScrollbarGrab, from.control);
    set(ImGuiCol_ScrollbarGrabHovered, from.control_hovered);
    set(ImGuiCol_ScrollbarGrabActive, from.text_muted);
    set(ImGuiCol_CheckMark, from.on_accent);
    set(ImGuiCol_CheckboxSelectedBg, from.accent);
    set(ImGuiCol_SliderGrab, from.accent);
    set(ImGuiCol_SliderGrabActive, from.accent_hovered);
    set(ImGuiCol_Button, from.control);
    set(ImGuiCol_ButtonHovered, from.control_hovered);
    set(ImGuiCol_ButtonActive, from.control_active);
    set(ImGuiCol_Header, from.control);
    set(ImGuiCol_HeaderHovered, from.control_hovered);
    set(ImGuiCol_HeaderActive, from.control_active);
    set(ImGuiCol_Separator, from.border);
    set(ImGuiCol_SeparatorHovered, from.accent);
    set(ImGuiCol_SeparatorActive, from.accent_hovered);
    set(ImGuiCol_ResizeGrip, none);
    set(ImGuiCol_ResizeGripHovered, from.accent);
    set(ImGuiCol_ResizeGripActive, from.accent_hovered);
    set(ImGuiCol_InputTextCursor, from.accent_hovered);
    set(ImGuiCol_TabHovered, from.control_hovered);
    set(ImGuiCol_Tab, from.window);
    set(ImGuiCol_TabSelected, from.control);
    set(ImGuiCol_TabSelectedOverline, from.accent);
    set(ImGuiCol_TabDimmed, from.window);
    set(ImGuiCol_TabDimmedSelected, from.control);
    set(ImGuiCol_TabDimmedSelectedOverline, from.border);
    set(ImGuiCol_DockingPreview, from.accent.with_alpha(110));
    set(ImGuiCol_DockingEmptyBg, from.window);
    set(ImGuiCol_PlotLines, from.accent);
    set(ImGuiCol_PlotLinesHovered, from.accent_hovered);
    set(ImGuiCol_PlotHistogram, from.accent);
    set(ImGuiCol_PlotHistogramHovered, from.accent_hovered);
    set(ImGuiCol_TableHeaderBg, from.window);
    set(ImGuiCol_TableBorderStrong, from.border);
    set(ImGuiCol_TableBorderLight, from.border.with_alpha(110));
    set(ImGuiCol_TableRowBg, none);
    set(ImGuiCol_TableRowBgAlt, from.popup);
    set(ImGuiCol_TextLink, from.accent_hovered);
    set(ImGuiCol_TextSelectedBg, from.accent.with_alpha(110));
    set(ImGuiCol_TreeLines, from.border);
    set(ImGuiCol_DragDropTarget, from.accent_hovered);
    set(ImGuiCol_DragDropTargetBg, from.accent.with_alpha(40));
    set(ImGuiCol_UnsavedMarker, from.warning);
    set(ImGuiCol_NavCursor, from.accent_hovered);
    set(ImGuiCol_NavWindowingHighlight, from.accent);
    set(ImGuiCol_NavWindowingDimBg, from.window.with_alpha(120));
    set(ImGuiCol_ModalWindowDimBg, from.window.with_alpha(150));
}

std::array<float, 4> linear(Color color) {
    const auto decode = [](std::uint8_t value) {
        const float srgb = static_cast<float>(value) / 255.0F;
        return srgb <= 0.04045F ? srgb / 12.92F : std::pow((srgb + 0.055F) / 1.055F, 2.4F);
    };
    return {decode(color.r), decode(color.g), decode(color.b),
            static_cast<float>(color.a) / 255.0F};
}

} // namespace aurore::editor::kit
