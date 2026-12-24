#pragma once

// ImGui's draw data as RHI draws (ADR-0047 Decision 3, 0047:T012): one vertex array and one array
// of 32-bit indices that already add each command's vertex offset and its list's place in the
// vertex array, so every draw is a plain draw_indexed of one buffer pair, whatever the number of
// lists or vertices. Scissors are in framebuffer pixels. No RHI call: the renderer records them.

#include <aurore/gpu_layouts/ui.hpp>
#include <aurore/rhi/command_list.hpp>

#include <cstdint>
#include <imgui.h>
#include <variant>
#include <vector>

#include "image_registry.hpp"
#include "shape.hpp"

namespace aurore::editor::ui {

// `index_count` indices from `first_index`, sampling `image` (kNoImage for a texture ImGui never
// had uploaded) inside `scissor`.
struct UiDraw {
    ImageToken image = kNoImage;
    rhi::ScissorRect scissor{};
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
};

// An ImDrawList::AddCallback command, called while the frame records. The pointers belong to the
// draw data, valid until the next ImGui::NewFrame().
struct UiCallback {
    const ImDrawList* list = nullptr;
    const ImDrawCmd* command = nullptr;
};

// `count` shapes from `first` in UiFrame::shapes, inside `scissor`.
struct UiShapes {
    rhi::ScissorRect scissor{};
    std::uint32_t first = 0;
    std::uint32_t count = 0;
};

// ImGuiPlatformIO::DrawCallback_ResetRenderState: the renderer binds its own state again.
struct UiResetState {};

using UiCommand = std::variant<UiDraw, UiShapes, UiCallback, UiResetState>;

struct UiFrame {
    // The framebuffer in pixels (DisplaySize times FramebufferScale, truncated); 0 x 0 when there
    // is nothing to draw (a minimized window).
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    // Display coordinates to clip space, DisplayPos at the top left.
    gpu_layouts::UiPushConstants constants{};
    std::vector<ImDrawVert> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<UiShape> shapes;
    // Where `indices` holds the six indices of a shape's corners, when there are shapes.
    std::uint32_t shape_indices = 0;
    std::vector<UiCommand> commands;
    // Draws and shapes dropped because their clip rectangle holds no pixel of the framebuffer.
    std::uint32_t clipped = 0;
    // Draws dropped because they name indices or vertices outside their list.
    std::uint32_t invalid = 0;
};

// Fills `frame` (its vectors keep their capacity) from `data`, the result of ImGui::Render().
// `reset` is the context's DrawCallback_ResetRenderState; a callback of
// add_shape becomes a shape, any other a UiCallback.
// An empty or invalid display gives an empty frame. Throws std::length_error for more vertices than
// 32-bit indices can address.
void translate_draw_data(const ImDrawData& data, ImDrawCallback reset, UiFrame& frame);

} // namespace aurore::editor::ui
