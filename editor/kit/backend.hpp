#pragma once

// What the sources of the kit share. The only header of the kit that shows ImGui: no other file
// includes it (tests/test_editor_includes.cpp).

#include <cstdint>
#include <imgui.h>
#include <string_view>

#include "layout.hpp"
#include "style.hpp"

namespace aurore::editor::kit {

[[nodiscard]] constexpr ImU32 pack(Color color) {
    return IM_COL32(color.r, color.g, color.b, color.a);
}
// A colour for a draw list: faded inside disabled().
[[nodiscard]] inline ImU32 ink(Color color) {
    return ImGui::GetColorU32(pack(color));
}
[[nodiscard]] constexpr ImVec2 vec(Vec2 value) {
    return {value.x, value.y};
}
[[nodiscard]] constexpr Vec2 vec(ImVec2 value) {
    return {.x = value.x, .y = value.y};
}
[[nodiscard]] inline const char* end_of(std::string_view text) {
    return text.data() + text.size();
}

// The part of `label` that shows: ImGui's rule that "##" starts the identifier.
[[nodiscard]] std::string_view visible_part(std::string_view label);

// How far widget `id` of the current window is in its change to `on` or back, from 0 to 1, as of
// the last step. Widgets that rest cost one look-up and store nothing.
[[nodiscard]] float transition(ImGuiID id);
// One frame of it, after the widget is known to be `on`. Returns the new state.
float step_transition(ImGuiID id, bool on);
// The transitions of one widget.
[[nodiscard]] constexpr ImGuiID hover_of(ImGuiID widget) {
    return widget ^ 0x9E3779B9U;
}
[[nodiscard]] constexpr ImGuiID value_of(ImGuiID widget) {
    return widget ^ 0x7F4A7C15U;
}

// Lets ImGui's own drawing of a widget disappear while it handles the input: the kit draws it.
void push_invisible(std::initializer_list<ImGuiCol> slots);

// At the start of a frame: Escape closes the last popup that is open, a menu with its submenus.
void close_popup_on_escape();

// The background, border and soft shadow of the popup, menu or tooltip that just began.
void popup_background();

} // namespace aurore::editor::kit
