#pragma once

// Drawing over the current window without a widget: marks on the view, placeholders.

#include <string_view>

#include "layout.hpp"
#include "style.hpp"

namespace aurore::editor::kit {

// Between, only what is inside `rect` shows.
Scope clip(const Rect& rect);

void draw_line(Vec2 from, Vec2 to, Color color, float thickness);
void draw_rect(const Rect& rect, Color color, float thickness = 1.0F);
void fill_rect(const Rect& rect, Color color);
void draw_circle(Vec2 center, float radius, Color color, float thickness);
void fill_circle(Vec2 center, float radius, Color color);
void draw_text(Vec2 position, std::string_view text, Color color);

} // namespace aurore::editor::kit
