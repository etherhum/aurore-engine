#include "paint.hpp"

#include "backend.hpp"

namespace aurore::editor::kit {

namespace {

ImDrawList& list() {
    return *ImGui::GetWindowDrawList();
}

} // namespace

Scope clip(const Rect& rect) {
    ImGui::PushClipRect({rect.min_x, rect.min_y}, {rect.max_x, rect.max_y}, true);
    return {true, &ImGui::PopClipRect};
}

void draw_line(Vec2 from, Vec2 to, Color color, float thickness) {
    list().AddLine(vec(from), vec(to), pack(color), thickness);
}

void draw_rect(const Rect& rect, Color color, float thickness) {
    list().AddRect({rect.min_x, rect.min_y}, {rect.max_x, rect.max_y}, pack(color), 0.0F,
                   thickness);
}

void fill_rect(const Rect& rect, Color color) {
    list().AddRectFilled({rect.min_x, rect.min_y}, {rect.max_x, rect.max_y}, pack(color));
}

void draw_circle(Vec2 center, float radius, Color color, float thickness) {
    list().AddCircle(vec(center), radius, pack(color), 0, thickness);
}

void fill_circle(Vec2 center, float radius, Color color) {
    list().AddCircleFilled(vec(center), radius, pack(color));
}

void draw_text(Vec2 position, std::string_view text, Color color) {
    list().AddText(vec(position), pack(color), text.data(), end_of(text));
}

} // namespace aurore::editor::kit
