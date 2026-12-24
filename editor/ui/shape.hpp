#pragma once

// Shapes of our own in ImGui's draw order (ADR-0054, 0051:T002): a rectangle with round corners, a
// border and a soft shadow, drawn by the UI renderer from one instance each. Sizes are in display
// coordinates, colours are sRGB with straight alpha (IM_COL32).

#include <cstdint>
#include <imgui.h>

namespace aurore::editor::ui {

// The instance the vertex shader reads (ui_shape.vert.slang).
struct UiShape {
    ImVec4 rect;                          // min x, min y, max x, max y
    ImVec4 radii{0.0F, 0.0F, 0.0F, 0.0F}; // top left, top right, bottom right, bottom left
    float border_width = 0.0F;            // inside the rectangle
    float shadow_size = 0.0F;             // how far the shadow reaches; 0 for none
    float shadow_offset = 0.0F;           // downwards
    float unused = 0.0F;
    ImU32 fill_top = 0;
    ImU32 fill_bottom = 0; // a vertical gradient from fill_top
    ImU32 border = 0;
    ImU32 shadow = 0;
};
static_assert(sizeof(UiShape) == 64);

// Adds the shape after what `list` holds, clipped like it. The list copies it. Shapes that follow
// each other with the same clip become one draw.
void add_shape(ImDrawList& list, const UiShape& shape);

// The callback add_shape stores, which names a shape to translate_draw_data; never called.
void shape_callback(const ImDrawList* list, const ImDrawCmd* command);

} // namespace aurore::editor::ui
