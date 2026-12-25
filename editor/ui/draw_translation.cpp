#include "draw_translation.hpp"

#include <aurore/core/logging.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <optional>
#include <stdexcept>

namespace aurore::editor::ui {

namespace {

// Beyond any swapchain; a display this large is a corrupt one.
constexpr float kMaxFramebufferExtent = 65536.0F;
// The width of clip space, from -1 to 1.
constexpr float kClipSpan = 2.0F;

[[nodiscard]] bool usable(float display, float scale) {
    const float pixels = display * scale;
    return std::isfinite(display) && std::isfinite(scale) && display > 0.0F && scale > 0.0F &&
           pixels >= 1.0F && pixels <= kMaxFramebufferExtent;
}

[[nodiscard]] ImageToken image_of(const ImDrawCmd& command) {
    // Not ImDrawCmd::GetTexID(), which asserts on a texture whose upload failed: such a draw is
    // skipped like any other draw without an image.
    return command.TexRef._TexData != nullptr ? command.TexRef._TexData->TexID
                                              : command.TexRef._TexID;
}

[[nodiscard]] bool is_reset(ImDrawCallback callback, ImDrawCallback reset) {
#ifdef ImDrawCallback_ResetRenderState
    // The value ImGui before 1.92.8 reserved for the request; never callable.
    if (callback == ImDrawCallback_ResetRenderState) {
        return true;
    }
#endif
    return reset != nullptr && callback == reset;
}

// A clip rectangle in framebuffer pixels, inside the framebuffer; nothing when no pixel is left.
// Truncated like ImGui's own renderers.
[[nodiscard]] std::optional<rhi::ScissorRect> scissor_of(const ImVec4& clip, const ImDrawData& data,
                                                         float width, float height) {
    const ImVec2 origin = data.DisplayPos;
    const ImVec2 scale = data.FramebufferScale;
    const float min_x = std::max((clip.x - origin.x) * scale.x, 0.0F);
    const float min_y = std::max((clip.y - origin.y) * scale.y, 0.0F);
    const float max_x = std::min((clip.z - origin.x) * scale.x, width);
    const float max_y = std::min((clip.w - origin.y) * scale.y, height);
    if (!(max_x > min_x) || !(max_y > min_y)) {
        return std::nullopt;
    }
    return rhi::ScissorRect{.x = static_cast<std::uint32_t>(min_x),
                            .y = static_cast<std::uint32_t>(min_y),
                            .width = static_cast<std::uint32_t>(max_x - min_x),
                            .height = static_cast<std::uint32_t>(max_y - min_y)};
}

// Appends the command's indices as absolute ones (`base` is the list's first vertex in the
// frame). False, with nothing appended, for an index outside the list's vertices.
[[nodiscard]] bool append_indices(const ImDrawList& list, const ImDrawCmd& command,
                                  std::size_t base, std::vector<std::uint32_t>& indices) {
    const std::size_t first = indices.size();
    const auto vertices = static_cast<std::size_t>(list.VtxBuffer.Size);
    // One resize and plain pointers: a frame holds thousands of indices, and the checked
    // accessors of a Debug build would cost more than the rest of the UI frame.
    indices.resize(first + command.ElemCount);
    const ImDrawIdx* const source = list.IdxBuffer.Data + command.IdxOffset;
    std::uint32_t* const target = indices.data() + first;
    for (std::uint32_t i = 0; i < command.ElemCount; ++i) {
        const std::size_t local = std::size_t{source[i]} + command.VtxOffset;
        if (local >= vertices) {
            indices.resize(first);
            return false;
        }
        target[i] = static_cast<std::uint32_t>(base + local);
    }
    return true;
}

// One draw command of `list`, whose first vertex is `base` in the frame: a UiDraw, or counted as
// clipped or invalid. An empty command is dropped.
void add_draw(const ImDrawList& list, const ImDrawCmd& command, std::size_t base,
              const ImDrawData& data, UiFrame& frame) {
    if (command.ElemCount == 0) {
        return;
    }
    if (std::size_t{command.IdxOffset} + command.ElemCount >
        static_cast<std::size_t>(list.IdxBuffer.Size)) {
        ++frame.invalid;
        return;
    }
    const std::optional<rhi::ScissorRect> scissor = scissor_of(
        command.ClipRect, data, static_cast<float>(frame.width), static_cast<float>(frame.height));
    if (!scissor) {
        ++frame.clipped;
        return;
    }
    const auto first = static_cast<std::uint32_t>(frame.indices.size());
    if (!append_indices(list, command, base, frame.indices)) {
        ++frame.invalid;
        return;
    }
    frame.commands.emplace_back(UiDraw{.image = image_of(command),
                                       .scissor = *scissor,
                                       .first_index = first,
                                       .index_count = command.ElemCount});
}

// A shape of add_shape, joined to the shapes just before it when the clip is the same.
void add_shape_command(const ImDrawCmd& command, const ImDrawData& data, UiFrame& frame) {
    if (command.UserCallbackData == nullptr || command.UserCallbackDataSize != sizeof(UiShape)) {
        ++frame.invalid;
        return;
    }
    const std::optional<rhi::ScissorRect> scissor = scissor_of(
        command.ClipRect, data, static_cast<float>(frame.width), static_cast<float>(frame.height));
    if (!scissor) {
        ++frame.clipped;
        return;
    }
    UiShape shape;
    std::memcpy(&shape, command.UserCallbackData, sizeof(shape));
    const auto index = static_cast<std::uint32_t>(frame.shapes.size());
    frame.shapes.push_back(shape);
    if (!frame.commands.empty()) {
        if (auto* last = std::get_if<UiShapes>(&frame.commands.back());
            last != nullptr && last->scissor == *scissor) {
            ++last->count;
            return;
        }
    }
    frame.commands.emplace_back(UiShapes{.scissor = *scissor, .first = index, .count = 1});
}

} // namespace

void add_shape(ImDrawList& list, const UiShape& shape) {
    list.AddCallback(shape_callback, const_cast<UiShape*>(&shape), sizeof(shape)); // copied
}

// Its address is what marks a shape. An empty body would be the same code as the renderer's reset
// marker, and the Release linkers on Windows give functions with the same code one address: every
// shape was then taken for a reset and not drawn (0051:T006a).
void shape_callback(const ImDrawList* /*list*/, const ImDrawCmd* /*command*/) {
    AURORE_LOG_ERROR("EditorUI", "A shape was called instead of drawn");
}

void translate_draw_data(const ImDrawData& data, ImDrawCallback reset, UiFrame& frame) {
    frame.width = 0;
    frame.height = 0;
    frame.constants = {};
    frame.vertices.clear();
    frame.indices.clear();
    frame.shapes.clear();
    frame.shape_indices = 0;
    frame.commands.clear();
    frame.clipped = 0;
    frame.invalid = 0;
    const ImVec2 display = data.DisplaySize;
    const ImVec2 scale = data.FramebufferScale;
    if (!data.Valid || !usable(display.x, scale.x) || !usable(display.y, scale.y)) {
        return;
    }
    frame.width = static_cast<std::uint32_t>(display.x * scale.x);
    frame.height = static_cast<std::uint32_t>(display.y * scale.y);
    frame.constants.scale[0] = kClipSpan / display.x;
    frame.constants.scale[1] = kClipSpan / display.y;
    frame.constants.translate[0] = -1.0F - (data.DisplayPos.x * frame.constants.scale[0]);
    frame.constants.translate[1] = -1.0F - (data.DisplayPos.y * frame.constants.scale[1]);

    for (const ImDrawList* list : data.CmdLists) {
        const std::size_t base = frame.vertices.size();
        if (base + static_cast<std::size_t>(list->VtxBuffer.Size) >
            std::numeric_limits<std::uint32_t>::max()) {
            throw std::length_error("translate_draw_data: more vertices than 32-bit indices reach");
        }
        frame.vertices.insert(frame.vertices.end(), list->VtxBuffer.begin(), list->VtxBuffer.end());
        for (const ImDrawCmd& command : list->CmdBuffer) {
            if (command.UserCallback == nullptr) {
                add_draw(*list, command, base, data, frame);
            } else if (is_reset(command.UserCallback, reset)) {
                frame.commands.emplace_back(UiResetState{});
            } else if (command.UserCallback == shape_callback) {
                add_shape_command(command, data, frame);
            } else {
                frame.commands.emplace_back(UiCallback{.list = list, .command = &command});
            }
        }
    }
    if (!frame.shapes.empty()) {
        frame.shape_indices = static_cast<std::uint32_t>(frame.indices.size());
        frame.indices.insert(frame.indices.end(), {0U, 1U, 2U, 2U, 1U, 3U});
    }
}

} // namespace aurore::editor::ui
