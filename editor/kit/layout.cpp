#include "layout.hpp"

#include <algorithm>
#include <imgui_internal.h> // the window with the focus

#include "backend.hpp"

namespace aurore::editor::kit {

std::string_view visible_part(std::string_view label) {
    return label.substr(0, label.find("##"));
}

float transition(ImGuiID id) {
    return ImGui::GetStateStorage()->GetFloat(id, 0.0F);
}

float step_transition(ImGuiID id, bool on) {
    ImGuiStorage& storage = *ImGui::GetStateStorage();
    const float target = on ? 1.0F : 0.0F;
    const float now = storage.GetFloat(id, 0.0F);
    if (now == target) {
        return now;
    }
    const float step = ImGui::GetIO().DeltaTime / style().transition;
    const float next = on ? std::min(1.0F, now + step) : std::max(0.0F, now - step);
    storage.SetFloat(id, next);
    return next;
}

void push_invisible(std::initializer_list<ImGuiCol> slots) {
    for (const ImGuiCol slot : slots) {
        ImGui::PushStyleColor(slot, 0U);
    }
}

Scope window(const char* title, const WindowOptions& options) {
    if (options.size.x > 0.0F && options.size.y > 0.0F) {
        ImGui::SetNextWindowSize(vec(options.size), ImGuiCond_FirstUseEver);
    }
    return {ImGui::Begin(title, options.open), &ImGui::End};
}

bool window_focused(const char* title) {
    const ImGuiWindow* const focused = GImGui->NavWindow;
    return focused != nullptr && focused->RootWindow == ImGui::FindWindowByName(title);
}

void focus_window(const char* title) {
    ImGui::SetWindowFocus(title);
}

void focus_next() {
    ImGui::SetKeyboardFocusHere();
}

Scope child(const char* id, Vec2 size, bool border) {
    return {
        ImGui::BeginChild(id, vec(size), border ? ImGuiChildFlags_Borders : ImGuiChildFlags_None),
        &ImGui::EndChild};
}

Scope ids(int id) {
    ImGui::PushID(id);
    return {true, &ImGui::PopID};
}

Scope ids(const char* id) {
    ImGui::PushID(id);
    return {true, &ImGui::PopID};
}

Scope disabled(bool off) {
    ImGui::BeginDisabled(off);
    return {true, &ImGui::EndDisabled};
}

void same_line() {
    ImGui::SameLine();
}

void separator() {
    ImGui::Separator();
}

void next_width(float width) {
    ImGui::SetNextItemWidth(width);
}

Scope label_room(float width) {
    ImGui::PushItemWidth(-width);
    return {true, &ImGui::PopItemWidth};
}

void follow_end() {
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0F);
    }
}

void space(Vec2 size) {
    ImGui::Dummy(vec(size));
}

Vec2 available() {
    return vec(ImGui::GetContentRegionAvail());
}

Vec2 cursor() {
    return vec(ImGui::GetCursorScreenPos());
}

void set_cursor(Vec2 position) {
    ImGui::SetCursorScreenPos(vec(position));
}

float line_height() {
    return ImGui::GetTextLineHeight();
}

float line_pitch() {
    return ImGui::GetTextLineHeightWithSpacing();
}

Vec2 text_size(std::string_view text) {
    return vec(ImGui::CalcTextSize(text.data(), end_of(text)));
}

float density() {
    return ImGui::GetIO().DisplayFramebufferScale.x;
}

} // namespace aurore::editor::kit
