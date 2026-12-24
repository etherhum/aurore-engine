#include "style.hpp"

#include <cmath>
#include <cstdlib>
#include <imgui.h>
#include <string_view>

namespace aurore::editor::kit {

namespace {

// Neutral greys with a blue accent, medium density.
constexpr Style kGraphite{
    .window = rgb(0x17181B),
    .panel = rgb(0x212327),
    .popup = rgb(0x292B30),
    .field = rgb(0x15161A),
    .field_hovered = rgb(0x1B1D22),
    .field_active = rgb(0x101114),
    .control = rgb(0x31343A),
    .control_hovered = rgb(0x3D4149),
    .control_active = rgb(0x292C31),
    .border = rgb(0x3A3D44),
    .shadow = rgb(0x000000).with_alpha(150),
    .text = rgb(0xE4E6EA),
    .text_muted = rgb(0x979CA6),
    .accent = rgb(0x3F7DEB),
    .accent_hovered = rgb(0x5B93F5),
    .on_accent = rgb(0xFFFFFF),
    .good = rgb(0x57C27A),
    .warning = rgb(0xF0B24A),
    .bad = rgb(0xF0695E),
    .font_size = 16.0F,
    .radius = 5.0F,
    .panel_radius = 7.0F,
    .padding = 10.0F,
    .control_padding_x = 9.0F,
    .control_padding_y = 4.0F,
    .spacing_x = 8.0F,
    .spacing_y = 6.0F,
    .shadow_size = 18.0F,
};

// Night blue with a teal accent, round and roomy.
constexpr Style kAurora{
    .window = rgb(0x0B1018),
    .panel = rgb(0x131A25),
    .popup = rgb(0x1A2331),
    .field = rgb(0x0C121B),
    .field_hovered = rgb(0x111A26),
    .field_active = rgb(0x080D14),
    .control = rgb(0x212C3D),
    .control_hovered = rgb(0x2C3A50),
    .control_active = rgb(0x1B2432),
    .border = rgb(0x2A374A),
    .shadow = rgb(0x000308).with_alpha(190),
    .text = rgb(0xE3EBF5),
    .text_muted = rgb(0x8797AD),
    .accent = rgb(0x2CC9B0),
    .accent_hovered = rgb(0x52DEC8),
    .on_accent = rgb(0x06201C),
    .good = rgb(0x5CD18B),
    .warning = rgb(0xF2BD5B),
    .bad = rgb(0xF4736F),
    .font_size = 17.0F,
    .radius = 8.0F,
    .panel_radius = 12.0F,
    .padding = 13.0F,
    .control_padding_x = 11.0F,
    .control_padding_y = 5.0F,
    .spacing_x = 9.0F,
    .spacing_y = 8.0F,
    .shadow_size = 28.0F,
};

// Near black without a tint, an orange accent, square and dense.
constexpr Style kCarbon{
    .window = rgb(0x0E0E0E),
    .panel = rgb(0x1A1A1A),
    .popup = rgb(0x222222),
    .field = rgb(0x0F0F0F),
    .field_hovered = rgb(0x161616),
    .field_active = rgb(0x0A0A0A),
    .control = rgb(0x2B2B2B),
    .control_hovered = rgb(0x383838),
    .control_active = rgb(0x222222),
    .border = rgb(0x363636),
    .shadow = rgb(0x000000).with_alpha(170),
    .text = rgb(0xDADADA),
    .text_muted = rgb(0x8E8E8E),
    .accent = rgb(0xF08A24),
    .accent_hovered = rgb(0xFFA145),
    .on_accent = rgb(0x1A0E02),
    .good = rgb(0x6CC070),
    .warning = rgb(0xE9C04F),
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
};

ImVec4 vec(Color color) {
    return ImGui::ColorConvertU32ToFloat4(IM_COL32(color.r, color.g, color.b, color.a));
}

} // namespace

// The styles the human chooses from; only the chosen one stays.
const Style& style() {
    static const Style& chosen = [] -> const Style& {
        const char* name = std::getenv("AURORE_EDITOR_STYLE");
        const std::string_view wanted = name != nullptr ? name : "";
        return wanted == "aurora" ? kAurora : wanted == "carbon" ? kCarbon : kGraphite;
    }();
    return chosen;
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
    set(ImGuiCol_Separator, from.window);
    set(ImGuiCol_SeparatorHovered, from.accent);
    set(ImGuiCol_SeparatorActive, from.accent_hovered);
    set(ImGuiCol_ResizeGrip, none);
    set(ImGuiCol_ResizeGripHovered, from.accent);
    set(ImGuiCol_ResizeGripActive, from.accent_hovered);
    set(ImGuiCol_InputTextCursor, from.accent_hovered);
    set(ImGuiCol_TabHovered, from.control_hovered);
    set(ImGuiCol_Tab, from.window);
    set(ImGuiCol_TabSelected, from.panel);
    set(ImGuiCol_TabSelectedOverline, from.accent);
    set(ImGuiCol_TabDimmed, from.window);
    set(ImGuiCol_TabDimmedSelected, from.panel);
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
    set(ImGuiCol_TableRowBgAlt, from.text.with_alpha(6));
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
