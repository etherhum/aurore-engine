#include "widgets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <imgui_internal.h> // PushMultiItemsWidths, TempInputIsActive
#include <string>

#include "../ui/shape.hpp"
#include "backend.hpp"
#include "icons.hpp"

namespace aurore::editor::kit {

namespace {

ImVec4 all(float radius) {
    return {radius, radius, radius, radius};
}

// How the display encodes a linear value, and back.
float encode(float value) {
    value = std::clamp(value, 0.0F, 1.0F);
    return value <= 0.0031308F ? value * 12.92F : (1.055F * std::pow(value, 1.0F / 2.4F)) - 0.055F;
}
float decode(float value) {
    return value <= 0.04045F ? value / 12.92F : std::pow((value + 0.055F) / 1.055F, 2.4F);
}

void put_text(ImVec2 position, std::string_view text, Color color) {
    ImGui::GetWindowDrawList()->AddText(position, ink(color), text.data(), end_of(text));
}

// The label at the right of a group of fields, on their line.
void label_after(const char* label) {
    if (const std::string_view shown = visible_part(label); !shown.empty()) {
        ImGui::SameLine(0.0F, ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(shown.data(), end_of(shown));
    }
}

// The look of the field that ImGui draws between the two calls: its background and border follow
// the pointer and the edit.
class FieldLook {
public:
    // `background` false when the caller draws its own.
    explicit FieldLook(const char* label, bool background = true) : id_(ImGui::GetID(label)) {
        const Style& look = style();
        const float hover = transition(hover_of(id_));
        const ImU32 fill = background ? pack(mix(look.field, look.field_hovered, hover)) : 0U;
        ImGui::PushStyleColor(ImGuiCol_FrameBg, fill);
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, fill);
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, fill);
        ImGui::PushStyleColor(ImGuiCol_Border,
                              ImGui::GetActiveID() == id_
                                  ? pack(look.accent)
                                  : pack(mix(look.border, look.text_muted, hover * 0.6F)));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0F);
    }
    ~FieldLook() {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);
        step_transition(hover_of(id_), ImGui::IsItemHovered() || ImGui::IsItemActive());
    }
    FieldLook(const FieldLook&) = delete;
    FieldLook& operator=(const FieldLook&) = delete;
    FieldLook(FieldLook&&) = delete;
    FieldLook& operator=(FieldLook&&) = delete;

    [[nodiscard]] ImGuiID id() const {
        return id_;
    }

private:
    ImGuiID id_;
};

using Format = std::array<char, 24>;

Format format_of(const NumberOptions& options) {
    Format format{};
    if ((options.mixed & 1U) != 0) {
        std::string_view(kMixed).copy(format.data(), format.size() - 1);
        return format;
    }
    static_cast<void>(std::snprintf(format.data(), format.size(), "%%.%df%s%s", options.decimals,
                                    *options.unit != 0 ? " " : "", options.unit));
    return format;
}

ImGuiSliderFlags flags_of(const NumberOptions& options) {
    ImGuiSliderFlags flags = ImGuiSliderFlags_None;
    if (options.limits) {
        flags |= ImGuiSliderFlags_AlwaysClamp;
    }
    if (options.logarithmic) {
        flags |= ImGuiSliderFlags_Logarithmic;
    }
    if (options.keep_precision) {
        flags |= ImGuiSliderFlags_NoRoundToFormat;
    }
    return flags;
}

// A slider of ImGui's over our own background: the part of the range below the value is filled.
bool slider_scalar(const char* label, ImGuiDataType type, void* value, const void* min,
                   const void* max, const char* format, ImGuiSliderFlags flags, float share) {
    const Style& look = style();
    const FieldLook field(label, false);
    if (!ImGui::TempInputIsActive(field.id())) {
        const ImVec2 from = ImGui::GetCursorScreenPos();
        const ImVec2 to(from.x + ImGui::CalcItemWidth(), from.y + ImGui::GetFrameHeight());
        const float hover = transition(hover_of(field.id()));
        ImDrawList& list = *ImGui::GetWindowDrawList();
        list.AddRectFilled(from, to, ink(mix(look.field, look.field_hovered, hover)), look.radius);
        const float end = std::lerp(from.x, to.x, std::clamp(share, 0.0F, 1.0F));
        if (end > from.x) {
            list.AddRectFilled(
                from, ImVec2(end, to.y),
                ink(mix(look.accent.with_alpha(70), look.accent.with_alpha(110), hover)),
                look.radius);
            list.AddRectFilled(ImVec2(std::max(from.x, end - 2.0F), from.y), ImVec2(end, to.y),
                               ink(mix(look.accent, look.accent_hovered, hover)));
        }
    }
    push_invisible({ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive});
    // The grab is where our fill ends.
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 1.0F);
    const bool changed = ImGui::SliderScalar(label, type, value, min, max, format, flags);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);
    return changed;
}

// The arrow of what opens, centred in the room before a label.
void draw_arrow(ImVec2 row, float room, float height, bool open, Color color) {
    const char* const icon = open ? icon::kCollapse : icon::kExpand;
    const float width = ImGui::CalcTextSize(icon).x;
    put_text({std::floor(row.x + ((room - width) * 0.5F)),
              std::floor(row.y + ((height - ImGui::GetFontSize()) * 0.5F))},
             icon, color);
}

// A header of ImGui's that handles the input, drawn by us.
struct Header {
    bool open = false;
    float hover = 0.0F;
    ImVec2 min;
    ImVec2 max;
};

Header header(const char* id, ImGuiTreeNodeFlags flags) {
    push_invisible({ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive, ImGuiCol_Text});
    const ImGuiID widget = ImGui::GetID(id);
    const bool open = (flags & ImGuiTreeNodeFlags_Framed) != 0
                          ? ImGui::CollapsingHeader(id, flags)
                          : ImGui::TreeNodeEx(id, flags, "%s", "");
    ImGui::PopStyleColor(4);
    return {.open = open,
            .hover = step_transition(hover_of(widget), ImGui::IsItemHovered()),
            .min = ImGui::GetItemRectMin(),
            .max = ImGui::GetItemRectMax()};
}

} // namespace

void text(std::string_view text) {
    ImGui::TextUnformatted(text.data(), end_of(text));
}

void text(std::string_view text, Color color) {
    ImGui::PushStyleColor(ImGuiCol_Text, pack(color));
    ImGui::TextUnformatted(text.data(), end_of(text));
    ImGui::PopStyleColor();
}

void text_muted(std::string_view text) {
    kit::text(text, style().text_muted);
}

void text_within(float width, std::string_view text, Color color) {
    const std::string_view line = text.substr(0, text.find('\n'));
    const float needed = text_size(line).x;
    if (needed <= width) {
        kit::text(line, color);
    } else {
        ImVec2 from = ImGui::GetCursorScreenPos();
        from.y += ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset;
        const ImVec2 to(from.x + std::max(1.0F, width), from.y + line_height());
        ImGui::PushStyleColor(ImGuiCol_Text, pack(color));
        ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), from, to, to.x, line.data(),
                                  end_of(line), nullptr);
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(to.x - from.x, line_height()));
    }
    if (needed > width || line.size() < text.size()) {
        tooltip(text);
    }
}

void paragraph(std::string_view text, Color color) {
    ImGui::PushTextWrapPos(0.0F);
    kit::text(text, color);
    ImGui::PopTextWrapPos();
}

void hint(std::string_view text) {
    paragraph(text, style().text_muted);
}

void tooltip(std::string_view text) {
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled) &&
        ImGui::BeginTooltip()) {
        popup_background();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0F);
        ImGui::TextUnformatted(text.data(), end_of(text));
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

bool button(const char* label, const ButtonOptions& options) {
    const Style& look = style();
    const std::string_view shown = visible_part(label);
    const ImVec2 text = shown.empty() ? ImVec2(0.0F, 0.0F) : vec(text_size(shown));
    const ImVec2 mark =
        options.icon != nullptr ? ImGui::CalcTextSize(options.icon) : ImVec2(0.0F, 0.0F);
    const float gap = !shown.empty() && options.icon != nullptr ? look.spacing_x * 0.6F : 0.0F;
    const float height = ImGui::GetFrameHeight();
    const float width = std::max(
        height, mark.x + gap + text.x +
                    (2.0F * (shown.empty() ? look.control_padding_y : look.control_padding_x)));

    ImGui::BeginDisabled(!options.enabled);
    const bool clicked = ImGui::InvisibleButton(label, ImVec2(width, height));
    const bool held = ImGui::IsItemActive();
    const float hover =
        step_transition(hover_of(ImGui::GetItemID()), ImGui::IsItemHovered() || held);

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    if (!options.flat || hover > 0.0F || options.active) {
        Color fill = options.active ? mix(look.accent, look.accent_hovered, hover)
                     : held         ? look.control_active
                                    : mix(look.control, look.control_hovered, hover);
        if (options.flat && !options.active) {
            fill = mix(fill.with_alpha(0), fill, hover);
        }
        ui::add_shape(*ImGui::GetWindowDrawList(), {.rect = {min.x, min.y, max.x, max.y},
                                                    .radii = all(look.radius),
                                                    .border_width = options.flat ? 0.0F : 1.0F,
                                                    .fill_top = ink(fill),
                                                    .fill_bottom = ink(fill),
                                                    .border = ink(look.border)});
    }
    const Color color = options.active ? look.on_accent : look.text;
    float x = std::floor((min.x + max.x - mark.x - gap - text.x) * 0.5F);
    const float y = std::floor((min.y + max.y - ImGui::GetFontSize()) * 0.5F);
    if (options.icon != nullptr) {
        put_text({x, y}, options.icon, color);
        x += mark.x + gap;
    }
    put_text({x, y}, shown, color);
    ImGui::EndDisabled();
    if (options.tooltip != nullptr) {
        tooltip(options.tooltip);
    }
    return clicked;
}

bool checkbox(const char* label, bool& value, bool mixed) {
    const Style& look = style();
    const ImGuiID id = ImGui::GetID(label);
    push_invisible({ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive,
                    ImGuiCol_CheckMark, ImGuiCol_CheckboxSelectedBg});
    const bool changed = ImGui::Checkbox(label, &value);
    ImGui::PopStyleColor(5);

    const float hover = step_transition(hover_of(id), ImGui::IsItemHovered());
    const float on = step_transition(value_of(id), value);
    constexpr float kInset = 2.0F;
    const float side = ImGui::GetFrameHeight() - (2.0F * kInset);
    const ImVec2 min(ImGui::GetItemRectMin().x + kInset, ImGui::GetItemRectMin().y + kInset);
    const ImVec2 max(min.x + side, min.y + side);
    ImDrawList& list = *ImGui::GetWindowDrawList();
    list.AddRectFilled(min, max,
                       ink(mix(mix(look.field, look.field_hovered, hover),
                               mix(look.accent, look.accent_hovered, hover), on)),
                       look.radius);
    if (on < 1.0F) {
        list.AddRect(min, max, ink(mix(look.border, look.text_muted, hover * 0.6F)), look.radius);
    }
    if (mixed) {
        const float y = std::floor((min.y + max.y) * 0.5F);
        const float inset = std::floor(side * 0.25F);
        list.AddRectFilled(ImVec2(min.x + inset, y - 1.0F), ImVec2(max.x - inset, y + 1.0F),
                           ink(on > 0.5F ? look.on_accent : look.text));
    } else if (on > 0.0F) {
        const ImVec2 mark = ImGui::CalcTextSize(icon::kCheck);
        put_text({std::floor((min.x + max.x - mark.x) * 0.5F),
                  std::floor((min.y + max.y - mark.y) * 0.5F)},
                 icon::kCheck, mix(look.on_accent.with_alpha(0), look.on_accent, on));
    }
    return changed;
}

bool choice(const char* id, std::span<const char* const> names, std::size_t& chosen) {
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    const std::size_t before = chosen;
    ImGui::PushID(id);
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i > 0) {
            constexpr float kGap = 1.0F;
            const float width =
                text_size(visible_part(names[i])).x + (2.0F * style().control_padding_x);
            if (ImGui::GetItemRectMax().x + kGap + width <= right) {
                ImGui::SameLine(0.0F, kGap);
            }
        }
        if (button(names[i], {.active = i == before})) {
            chosen = i;
        }
    }
    ImGui::PopID();
    return chosen != before;
}

bool drag(const char* label, float& value, const NumberOptions& options) {
    const FieldLook field(label);
    const Limits limits = options.limits.value_or(Limits{});
    return ImGui::DragFloat(label, &value, options.speed, limits.min, limits.max,
                            format_of(options).data(), flags_of(options));
}

bool drag3(const char* label, std::span<float, 3> values, const NumberOptions& options) {
    // One widget for the caller: the group reports the edit of any of the three.
    ImGui::BeginGroup();
    ImGui::PushID(label);
    ImGui::PushMultiItemsWidths(3, ImGui::CalcItemWidth());
    bool changed = false;
    for (std::size_t i = 0; i < values.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        if (i > 0) {
            ImGui::SameLine(0.0F, ImGui::GetStyle().ItemInnerSpacing.x);
        }
        NumberOptions own = options;
        own.mixed = (options.mixed >> i) & 1U;
        changed |= drag("", values[i], own);
        ImGui::PopID();
        ImGui::PopItemWidth();
    }
    ImGui::PopID();
    label_after(label);
    ImGui::EndGroup();
    return changed;
}

bool slider(const char* label, float& value, const NumberOptions& options) {
    const Limits limits = options.limits.value_or(Limits{.min = 0.0F, .max = 1.0F});
    const float range = limits.max - limits.min;
    return slider_scalar(label, ImGuiDataType_Float, &value, &limits.min, &limits.max,
                         format_of(options).data(), flags_of(options),
                         range > 0.0F && options.mixed == 0 ? (value - limits.min) / range : 0.0F);
}

bool slider(const char* label, std::uint32_t& value, std::uint32_t min, std::uint32_t max) {
    const float share = max > min && value > min
                            ? static_cast<float>(value - min) / static_cast<float>(max - min)
                            : 0.0F;
    return slider_scalar(label, ImGuiDataType_U32, &value, &min, &max, "%u",
                         ImGuiSliderFlags_AlwaysClamp, share);
}

bool number(const char* label, std::uint32_t& value) {
    const FieldLook field(label);
    return ImGui::InputScalar(label, ImGuiDataType_U32, &value);
}

bool text_field(const char* label, std::span<char> buffer, const char* hint) {
    const FieldLook field(label);
    return ImGui::InputTextWithHint(label, hint, buffer.data(), buffer.size());
}

Scope combo(const char* label, std::string_view current) {
    const Style& look = style();
    const float height = ImGui::GetFrameHeight();
    // The field, its text cut before the arrow, and the label are one widget.
    ImGui::BeginGroup();
    const bool pressed =
        ImGui::InvisibleButton(label, ImVec2(std::max(1.0F, ImGui::CalcItemWidth()), height));
    const ImGuiID id = ImGui::GetItemID();
    const ImGuiID list_id = value_of(id);
    const bool was_open = ImGui::IsPopupOpen(list_id, ImGuiPopupFlags_None);
    const float hover = step_transition(hover_of(id), ImGui::IsItemHovered() || was_open);
    const ImRect field(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImDrawList& list = *ImGui::GetWindowDrawList();
    list.AddRectFilled(field.Min, field.Max, ink(mix(look.control, look.control_hovered, hover)),
                       look.radius);
    list.AddRect(field.Min, field.Max, ink(look.border), look.radius);
    const float text_end = field.Max.x - height;
    ImGui::PushClipRect(field.Min, ImVec2(text_end, field.Max.y), true);
    put_text({field.Min.x + look.control_padding_x, field.Min.y + look.control_padding_y}, current,
             look.text);
    ImGui::PopClipRect();
    draw_arrow({text_end, field.Min.y}, height, height, true, look.text_muted);
    label_after(label);
    ImGui::EndGroup();

    if (pressed && !was_open) {
        ImGui::OpenPopupEx(list_id);
    }
    const bool open = ImGui::BeginComboPopup(list_id, field, ImGuiComboFlags_HeightLarge);
    if (open) {
        popup_background();
    }
    return {open, open ? &ImGui::EndCombo : nullptr};
}

bool option(std::string_view text, bool selected) {
    const Style& look = style();
    const ImVec2 size = vec(text_size(text));
    ImGui::PushID(text.data(), end_of(text));
    push_invisible({ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive});
    const ImVec2 from = ImGui::GetCursorScreenPos();
    const bool chosen =
        ImGui::Selectable("##option", selected, ImGuiSelectableFlags_None,
                          ImVec2(std::max(size.x, ImGui::GetContentRegionAvail().x), size.y));
    ImGui::PopStyleColor(3);
    if (ImGui::IsItemHovered()) {
        ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                  ink(look.control_hovered), look.radius);
    }
    put_text(from, text, selected ? look.accent_hovered : look.text);
    ImGui::PopID();
    return chosen;
}

bool result_row(const char* id, std::string_view text, const ResultRowOptions& options) {
    const Style& look = style();
    const ImVec2 from = ImGui::GetCursorScreenPos();
    push_invisible({ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive});
    ImGui::PushID(id);
    const bool clicked =
        ImGui::Selectable("##row", options.current, ImGuiSelectableFlags_NoAutoClosePopups,
                          ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize()));
    ImGui::PopID();
    ImGui::PopStyleColor(3);
    if (options.reveal) {
        ImGui::ScrollToItem(ImGuiScrollFlags_KeepVisibleEdgeY);
    }
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    ImDrawList& list = *ImGui::GetWindowDrawList();
    if (options.current) {
        constexpr float kStrength = 0.35F; // of the accent, so that the muted text stays readable
        list.AddRectFilled(min, max, ink(mix(look.popup, look.accent, kStrength)), look.radius);
    } else if (options.enabled && ImGui::IsItemHovered()) {
        list.AddRectFilled(min, max, ink(look.control_hovered), look.radius);
    }
    const float inset = look.control_padding_x;
    put_text({from.x + inset, from.y}, text, options.enabled ? look.text : look.text_muted);
    const float room = from.x + inset + text_size(text).x + look.spacing_x;
    put_text({std::max(room, max.x - inset - text_size(options.right).x), from.y}, options.right,
             look.text_muted);
    return clicked && options.enabled;
}

bool color_edit(const char* label, std::span<float> channels, ColorNumbers numbers, bool picker,
                bool mixed) {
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
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0F);
    bool changed = has_alpha ? ImGui::ColorEdit4("##numbers", channels.data(), flags)
                             : ImGui::ColorEdit3("##numbers", channels.data(), flags);
    ImGui::PopStyleVar();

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
    if (mixed) {
        const ImVec2 dash = ImGui::CalcTextSize(kMixed);
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 at(std::floor(min.x + ((swatch - dash.x) * 0.5F)),
                        std::floor(min.y + ((swatch - dash.y) * 0.5F)));
        const bool light = (shown[0] * 0.3F) + (shown[1] * 0.6F) + (shown[2] * 0.1F) > 0.5F;
        ImGui::GetWindowDrawList()->AddText(at, light ? IM_COL32_BLACK : IM_COL32_WHITE, kMixed);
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
    label_after(label);
    ImGui::PopID();
    ImGui::EndGroup();
    return changed;
}

bool section(const char* label) {
    const Style& look = style();
    const Header head =
        header(label, ImGuiTreeNodeFlags_CollapsingHeader | ImGuiTreeNodeFlags_DefaultOpen);
    const float height = head.max.y - head.min.y;
    ImGui::GetWindowDrawList()->AddRectFilled(
        head.min, head.max, ink(mix(look.control, look.control_hovered, head.hover)), look.radius);
    draw_arrow(head.min, height, height, head.open, look.text_muted);
    put_text({head.min.x + height, std::floor(head.min.y + look.control_padding_y)},
             visible_part(label), look.text);
    return head.open;
}

Scope tree(const char* label, bool open_at_first) {
    const Style& look = style();
    const ImVec2 from = ImGui::GetCursorScreenPos();
    const Header head = header(
        label, ImGuiTreeNodeFlags_SpanAvailWidth |
                   (open_at_first ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None));
    const Color color = mix(look.text_muted, look.text, 0.5F + (0.5F * head.hover));
    const float room = ImGui::GetFontSize() + look.spacing_x;
    draw_arrow(from, room, ImGui::GetFontSize(), head.open, color);
    put_text({from.x + room, from.y}, visible_part(label), color);
    return {head.open, head.open ? &ImGui::TreePop : nullptr};
}

Scope tree_row(const char* id, std::string_view text, const TreeRowOptions& options) {
    const Style& look = style();
    const ImVec2 from = ImGui::GetCursorScreenPos();
    const float half_gap = look.spacing_y * 0.5F;
    const ImVec2 min(from.x, from.y - half_gap);
    const ImVec2 max(from.x + ImGui::GetContentRegionAvail().x,
                     from.y + ImGui::GetFontSize() + half_gap);
    const Header head =
        header(id, ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                       ImGuiTreeNodeFlags_DefaultOpen |
                       (options.leaf ? ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen
                                     : ImGuiTreeNodeFlags_None));
    ImDrawList& list = *ImGui::GetWindowDrawList();
    const bool main = options.selected && options.main;
    if (options.selected) {
        constexpr float kOthers = 0.35F; // of the accent, for the selected rows but the main one
        const Color accent = mix(look.accent, look.accent_hovered, head.hover);
        list.AddRectFilled(min, max, ink(main ? accent : mix(look.panel, accent, kOthers)),
                           look.radius);
    } else if (head.hover > 0.0F) {
        list.AddRectFilled(min, max,
                           ink(mix(look.control.with_alpha(0), look.control_hovered, head.hover)),
                           look.radius);
    }
    const Color color = main ? look.on_accent : look.text;
    // Where ImGui expects the arrow and the label.
    const float room = ImGui::GetTreeNodeToLabelSpacing();
    if (!options.leaf) {
        draw_arrow(from, room, ImGui::GetFontSize(), head.open,
                   main ? look.on_accent : look.text_muted);
    }
    put_text({from.x + room, from.y}, text, color);
    const bool below = head.open && !options.leaf;
    return {below, below ? &ImGui::TreePop : nullptr};
}

Scope table(const char* id, std::span<const Column> columns) {
    const bool open =
        ImGui::BeginTable(id, static_cast<int>(columns.size()),
                          ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
                              ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV);
    if (open) {
        ImGui::TableSetupScrollFreeze(0, 1);
        for (const Column& column : columns) {
            const bool fixed = column.width > 0.0F;
            ImGui::TableSetupColumn(column.name,
                                    fixed ? ImGuiTableColumnFlags_WidthFixed
                                          : ImGuiTableColumnFlags_WidthStretch,
                                    fixed ? column.width : column.weight);
        }
        ImGui::TableHeadersRow();
    }
    return {open, open ? &ImGui::EndTable : nullptr};
}

void table_rows(std::size_t count, float height, const std::function<void(std::size_t)>& draw) {
    ImGuiListClipper clipper;
    // A row is as high as its content plus the cell padding above and below it.
    clipper.Begin(static_cast<int>(count), height + (2.0F * ImGui::GetStyle().CellPadding.y));
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            ImGui::TableNextRow(ImGuiTableRowFlags_None, height);
            ImGui::TableSetColumnIndex(0);
            ImGui::PushID(row);
            draw(static_cast<std::size_t>(row));
            ImGui::PopID();
        }
    }
}

bool table_row(bool selected, float height) {
    const Style& look = style();
    ImGui::PushStyleColor(ImGuiCol_Header, pack(look.accent.with_alpha(70)));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered,
                          pack(selected ? look.accent.with_alpha(110) : look.control_hovered));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, pack(look.accent.with_alpha(110)));
    const bool clicked = ImGui::Selectable("##row", selected, ImGuiSelectableFlags_SpanAllColumns,
                                           ImVec2(0.0F, height));
    ImGui::PopStyleColor(3);
    return clicked;
}

void next_cell() {
    ImGui::TableNextColumn();
}

void image(std::uint64_t token, Vec2 size) {
    ImGui::Image(static_cast<ImTextureID>(token), vec(size));
}

void card(const Rect& rect) {
    const Style& look = style();
    const Color fill = look.popup.with_alpha(246);
    ui::add_shape(*ImGui::GetWindowDrawList(),
                  {.rect = {rect.min_x, rect.min_y, rect.max_x, rect.max_y},
                   .radii = all(look.radius),
                   .border_width = 1.0F,
                   .shadow_size = look.shadow_size,
                   .shadow_offset = look.shadow_size * 0.3F,
                   .fill_top = pack(fill),
                   .fill_bottom = pack(fill),
                   .border = pack(look.border),
                   .shadow = pack(look.shadow)});
}

} // namespace aurore::editor::kit
