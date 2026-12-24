#include "widgets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <imgui.h>
#include <string_view>

#include "../ui/shape.hpp"

namespace aurore::editor::kit {

namespace {

constexpr float kDisabledAlpha = 0.45F;

ImU32 pack(Color color) {
    return IM_COL32(color.r, color.g, color.b, color.a);
}

ImVec4 all(float radius) {
    return {radius, radius, radius, radius};
}

// Where the visible part of `label` ends: ImGui's rule that "##" starts the identifier.
const char* visible_end(const char* label) {
    const std::string_view text = label;
    return label + std::min(text.find("##"), text.size());
}

// How the display encodes a linear value, and back.
float encode(float value) {
    value = std::clamp(value, 0.0F, 1.0F);
    return value <= 0.0031308F ? value * 12.92F : (1.055F * std::pow(value, 1.0F / 2.4F)) - 0.055F;
}
float decode(float value) {
    return value <= 0.04045F ? value / 12.92F : std::pow((value + 0.055F) / 1.055F, 2.4F);
}

void surface(ImDrawList& list, ImVec2 min, ImVec2 max, Color fill, float radius) {
    const Style& look = style();
    ui::add_shape(list, {.rect = {min.x, min.y, max.x, max.y},
                         .radii = all(radius),
                         .border_width = 1.0F,
                         .shadow_size = look.shadow_size,
                         .shadow_offset = look.shadow_size * 0.3F,
                         .fill_top = pack(fill),
                         .fill_bottom = pack(fill),
                         .border = pack(look.border),
                         .shadow = pack(look.shadow)});
}

} // namespace

bool button(const char* label, const ButtonOptions& options) {
    const Style& look = style();
    const char* const text_end = visible_end(label);
    const bool has_text = text_end != label;
    const ImVec2 text = has_text ? ImGui::CalcTextSize(label, text_end) : ImVec2(0.0F, 0.0F);
    const ImVec2 mark =
        options.icon != nullptr ? ImGui::CalcTextSize(options.icon) : ImVec2(0.0F, 0.0F);
    const float gap = has_text && options.icon != nullptr ? look.spacing_x * 0.6F : 0.0F;
    const float height = ImGui::GetFrameHeight();
    const float width = std::max(
        height, mark.x + gap + text.x +
                    (has_text ? 2.0F * look.control_padding_x : 2.0F * look.control_padding_y));

    ImGui::BeginDisabled(!options.enabled);
    const bool clicked = ImGui::InvisibleButton(label, ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    const bool held = ImGui::IsItemActive();
    ImGui::EndDisabled();

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const float opacity = options.enabled ? 1.0F : kDisabledAlpha;
    const auto faded = [opacity](Color color) {
        return pack(
            color.with_alpha(static_cast<std::uint8_t>(static_cast<float>(color.a) * opacity)));
    };
    if (!options.flat || hovered || held || options.active) {
        const Color fill = options.active ? (hovered ? look.accent_hovered : look.accent)
                           : held         ? look.control_active
                           : hovered      ? look.control_hovered
                                          : look.control;
        ui::add_shape(list, {.rect = {min.x, min.y, max.x, max.y},
                             .radii = all(look.radius),
                             .border_width = options.flat ? 0.0F : 1.0F,
                             .fill_top = faded(fill),
                             .fill_bottom = faded(fill),
                             .border = faded(look.border)});
    }
    const ImU32 ink = faded(options.active ? look.on_accent : look.text);
    float x = std::floor((min.x + max.x - mark.x - gap - text.x) * 0.5F);
    const float y = std::floor((min.y + max.y - ImGui::GetFontSize()) * 0.5F);
    if (options.icon != nullptr) {
        list.AddText(ImVec2(x, y), ink, options.icon);
        x += mark.x + gap;
    }
    if (has_text) {
        list.AddText(ImVec2(x, y), ink, label, text_end);
    }
    if (options.tooltip != nullptr &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled) &&
        ImGui::BeginTooltip()) {
        popup_background();
        ImGui::TextUnformatted(options.tooltip);
        ImGui::EndTooltip();
    }
    return clicked;
}

void card(const Rect& rect) {
    surface(*ImGui::GetWindowDrawList(), {rect.min_x, rect.min_y}, {rect.max_x, rect.max_y},
            style().popup.with_alpha(246), style().radius);
}

void popup_background() {
    const ImVec2 min = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    ImDrawList& list = *ImGui::GetWindowDrawList();
    list.PushClipRectFullScreen(); // the shadow lies outside the popup
    surface(list, min, {min.x + size.x, min.y + size.y}, style().popup, style().panel_radius);
    list.PopClipRect();
}

void begin_selected_row() {
    const Style& look = style();
    ImGui::PushStyleColor(ImGuiCol_Header, pack(look.accent));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, pack(look.accent_hovered));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, pack(look.accent));
    ImGui::PushStyleColor(ImGuiCol_Text, pack(look.on_accent));
}

void end_selected_row() {
    ImGui::PopStyleColor(4);
}

bool color_edit(const char* label, std::span<float> channels, ColorNumbers numbers, bool picker) {
    const bool has_alpha = channels.size() == 4;
    const Style& look = style();
    const float swatch = ImGui::GetFrameHeight();
    ImGuiColorEditFlags flags = ImGuiColorEditFlags_NoSmallPreview | ImGuiColorEditFlags_NoPicker |
                                ImGuiColorEditFlags_NoLabel;
    if (numbers != ColorNumbers::Bytes) {
        flags |= ImGuiColorEditFlags_Float;
    }
    if (numbers == ColorNumbers::Hdr) {
        flags |= ImGuiColorEditFlags_HDR;
    }

    // One item for the caller, like ImGui's: the group reports activation of the numbers.
    ImGui::BeginGroup();
    ImGui::PushID(label);
    ImGui::SetNextItemWidth(std::max(1.0F, ImGui::CalcItemWidth() - swatch - look.spacing_x));
    bool changed = has_alpha ? ImGui::ColorEdit4("##numbers", channels.data(), flags)
                             : ImGui::ColorEdit3("##numbers", channels.data(), flags);

    std::array<float, 4> shown{encode(channels[0]), encode(channels[1]), encode(channels[2]),
                               has_alpha ? channels[3] : 1.0F};
    const ImVec4 color(shown[0], shown[1], shown[2], shown[3]);
    const ImGuiColorEditFlags alpha =
        has_alpha ? ImGuiColorEditFlags_AlphaPreviewHalf : ImGuiColorEditFlags_NoAlpha;
    ImGui::SameLine(0.0F, look.spacing_x);
    if (ImGui::ColorButton("##swatch", color, alpha | ImGuiColorEditFlags_NoTooltip,
                           ImVec2(swatch, swatch)) &&
        picker) {
        ImGui::OpenPopup("picker");
    }
    if (ImGui::BeginPopup("picker")) {
        popup_background();
        ImGui::SetNextItemWidth(swatch * 9.0F);
        if (ImGui::ColorPicker4(
                "##picker", shown.data(),
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoSidePreview |
                    (has_alpha ? ImGuiColorEditFlags_AlphaBar : ImGuiColorEditFlags_NoAlpha))) {
            for (std::size_t i = 0; i < 3; ++i) {
                channels[i] = decode(shown[i]);
            }
            if (has_alpha) {
                channels[3] = shown[3];
            }
            changed = true;
        }
        ImGui::EndPopup();
    }
    if (const char* end = visible_end(label); end != label) {
        ImGui::SameLine(0.0F, ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label, end);
    }
    ImGui::PopID();
    ImGui::EndGroup();
    return changed;
}

} // namespace aurore::editor::kit
