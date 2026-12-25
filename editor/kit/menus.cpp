#include "menus.hpp"

#include <imgui_internal.h> // the open popups, and closing the last

#include "../ui/shape.hpp"
#include "backend.hpp"

namespace aurore::editor::kit {

void popup_background() {
    const Style& look = style();
    const float radius = look.panel_radius;
    const ImVec2 min = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    ImDrawList& list = *ImGui::GetWindowDrawList();
    list.PushClipRectFullScreen(); // the shadow lies outside the popup
    ui::add_shape(list, {.rect = {min.x, min.y, min.x + size.x, min.y + size.y},
                         .radii = {radius, radius, radius, radius},
                         .border_width = 1.0F,
                         .shadow_size = look.shadow_size,
                         .shadow_offset = look.shadow_size * 0.3F,
                         .fill_top = pack(look.popup),
                         .fill_bottom = pack(look.popup),
                         .border = pack(look.border),
                         .shadow = pack(look.shadow)});
    list.PopClipRect();
}

namespace {

bool closed_by_escape = false; // this frame

Scope with_background(bool open, void (*end)()) {
    if (open) {
        popup_background();
    }
    return {open, open ? end : nullptr};
}

} // namespace

Scope menu_bar() {
    const bool open = ImGui::BeginMainMenuBar();
    return {open, open ? &ImGui::EndMainMenuBar : nullptr};
}

Scope menu(const char* label, bool enabled) {
    return with_background(ImGui::BeginMenu(label, enabled), &ImGui::EndMenu);
}

bool menu_item(const char* label, const MenuItemOptions& options) {
    // The mark is drawn on the popup, not on a box as in a checkbox.
    ImGui::PushStyleColor(ImGuiCol_CheckMark, pack(style().accent));
    const bool chosen = ImGui::MenuItem(label, options.shortcut, options.checked, options.enabled);
    ImGui::PopStyleColor();
    return chosen;
}

void open_popup(const char* id) {
    ImGui::OpenPopup(id);
}

Scope popup(const char* id) {
    return with_background(ImGui::BeginPopup(id), &ImGui::EndPopup);
}

void close_popup() {
    ImGui::CloseCurrentPopup();
}

Scope modal(const char* id) {
    const ImVec2 middle = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(middle, ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    return with_background(ImGui::BeginPopupModal(id, nullptr,
                                                  ImGuiWindowFlags_AlwaysAutoResize |
                                                      ImGuiWindowFlags_NoTitleBar |
                                                      ImGuiWindowFlags_NoSavedSettings),
                           &ImGui::EndPopup);
}

Scope overlay(const char* id) {
    constexpr float kFromTop = 0.14F; // of the window's height
    const ImGuiViewport& screen = *ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(screen.GetCenter().x, screen.Pos.y + (screen.Size.y * kFromTop)),
                            ImGuiCond_Always, ImVec2(0.5F, 0.0F));
    return with_background(ImGui::BeginPopup(id), &ImGui::EndPopup);
}

Scope context_menu() {
    return with_background(ImGui::BeginPopupContextItem(), &ImGui::EndPopup);
}

void close_popup_on_escape() {
    closed_by_escape = false;
    // A text field in the popup takes Escape first.
    if (GImGui->OpenPopupStack.empty() || ImGui::GetIO().WantTextInput ||
        !ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        return;
    }
    // A menu closes with its submenus: one closed alone would open again under the pointer.
    int last = GImGui->OpenPopupStack.Size - 1;
    const auto is_submenu = [](const ImGuiPopupData& popup) {
        return popup.Window != nullptr && (popup.Window->Flags & ImGuiWindowFlags_ChildMenu) != 0;
    };
    while (last > 0 && is_submenu(GImGui->OpenPopupStack[last])) {
        --last;
    }
    ImGui::ClosePopupToLevel(last, true);
    closed_by_escape = true;
}

bool popup_open() {
    return closed_by_escape ||
           ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
}

} // namespace aurore::editor::kit
