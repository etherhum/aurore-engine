#include "input.hpp"

#include "backend.hpp"

namespace aurore::editor::kit {

namespace {

ImGuiHoveredFlags hover_flags(bool during_drag) {
    // What is dragged is the active widget, which blocks the default hover.
    return during_drag ? ImGuiHoveredFlags_AllowWhenBlockedByActiveItem : ImGuiHoveredFlags_None;
}

ImGuiKey imgui_key(Key key) {
    switch (key) {
    case Key::Enter:
        return ImGuiKey_Enter;
    case Key::Escape:
        return ImGuiKey_Escape;
    case Key::Backspace:
        return ImGuiKey_Backspace;
    case Key::Delete:
        return ImGuiKey_Delete;
    case Key::F2:
        return ImGuiKey_F2;
    case Key::F4:
        return ImGuiKey_F4;
    case Key::Up:
        return ImGuiKey_UpArrow;
    case Key::Down:
        return ImGuiKey_DownArrow;
    default:
        return static_cast<ImGuiKey>(ImGuiKey_A + static_cast<int>(key));
    }
}

} // namespace

bool item_activated() {
    return ImGui::IsItemActivated();
}

bool item_deactivated() {
    return ImGui::IsItemDeactivated();
}

bool item_active() {
    return ImGui::IsItemActive();
}

bool item_clicked() {
    return ImGui::IsItemClicked();
}

bool item_hovered(bool during_drag) {
    return ImGui::IsItemHovered(hover_flags(during_drag));
}

bool item_visible() {
    return ImGui::IsItemVisible();
}

Rect item_rect() {
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    return {.min_x = min.x, .min_y = min.y, .max_x = max.x, .max_y = max.y};
}

bool any_item_active() {
    return ImGui::IsAnyItemActive();
}

std::uint32_t item_name(const char* label) {
    return ImGui::GetID(label);
}

bool window_hovered(bool during_drag) {
    return ImGui::IsWindowHovered(hover_flags(during_drag));
}

Mouse mouse() {
    const ImGuiIO& io = ImGui::GetIO();
    return {.position = vec(io.MousePos),
            .pressed_at = vec(io.MouseClickedPos[ImGuiMouseButton_Left]),
            .left_pressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left, false),
            .left_down = ImGui::IsMouseDown(ImGuiMouseButton_Left),
            .right_down = ImGui::IsMouseDown(ImGuiMouseButton_Right),
            .middle_down = ImGui::IsMouseDown(ImGuiMouseButton_Middle),
            .wheel = io.MouseWheel != 0.0F || io.MouseWheelH != 0.0F};
}

Modifiers modifiers() {
    // ImGui reports Cmd as KeyCtrl on a Mac, and Ctrl as KeySuper.
    const ImGuiIO& io = ImGui::GetIO();
    return {.command = io.KeyCtrl, .shift = io.KeyShift, .alt = io.KeyAlt, .other = io.KeySuper};
}

bool key_pressed(Key key, bool repeat) {
    return ImGui::IsKeyPressed(imgui_key(key), repeat);
}

bool wants_text() {
    return ImGui::GetIO().WantTextInput;
}

} // namespace aurore::editor::kit
