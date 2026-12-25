#pragma once

#include <aurore/ecs/entity.hpp>
#include <aurore/ecs/registry.hpp>

#include <cstdint>
#include <optional>
#include <utility>

#include "frame_options.hpp"
#include "selection_state.hpp"

namespace aurore::editor {

// ADR-0017 coordinate/input admission. Pure value logic: no ImGui, RHI, Scene or
// Registry observers, so the exact half-open boundaries and exclusions are
// testable without a window. All screen values share ImGui's coordinate space.
struct ViewportPoint {
    float x = 0.0F;
    float y = 0.0F;
};

// Color and ID targets share a render extent, in pixels. The offset and the displayed size are in
// ImGui units, which hold more than one pixel on a Retina display.
struct ViewportLayout {
    RenderSize render;
    ViewportPoint offset;
    ViewportPoint display;
};

// The pixels to render per ImGui unit (0049 D4): all those of the display, or half of them in each
// direction. `framebuffer_scale` is ImGui's; one that is not a positive number counts as 1.
[[nodiscard]] float viewport_density(float framebuffer_scale, bool half_resolution) noexcept;

// Without a fixed extent the image takes the whole pixels of the panel at `density`. An explicit
// extent ignores the density: it is fitted into the panel without stretching, leaving margins
// outside the image item.
[[nodiscard]] std::optional<ViewportLayout>
viewport_layout(ViewportPoint available, std::optional<RenderSize> fixed = std::nullopt,
                float density = 1.0F) noexcept;

// Value observation of the displayed image item and the rendered extent behind it.
struct ViewportImageRegion {
    ViewportPoint min{};
    ViewportPoint max{};
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    bool visible = false;
};

struct ViewportTexel {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
};

// Visible item with finite positive displayed size and a nonzero rendered extent.
[[nodiscard]] bool viewport_image_available(const ViewportImageRegion& image) noexcept;
[[nodiscard]] bool same_viewport_image(const ViewportImageRegion& lhs,
                                       const ViewportImageRegion& rhs) noexcept;

// Admits [min.x,max.x) x [min.y,max.y) and maps with
// floor(local / displayed_size * rendered_extent), top-left to top-left. There is
// no extra Y flip/DPI factor and outside points are never clamped.
[[nodiscard]] std::optional<ViewportTexel> viewport_texel_at(const ViewportImageRegion& image,
                                                             ViewportPoint point) noexcept;

// One UI frame's observations about a possible viewport click.
struct ViewportPickInput {
    // Fresh non-repeating left-down this frame, and the pointer position
    // recorded at that press (the gesture origin).
    bool left_pressed = false;
    ViewportPoint press_position{};
    // Default-flag hover of the current image item: ImGui's own popup, active
    // widget and overlapping-window blocking, not a previous frame's flag.
    bool image_item_hovered = false;
    bool drag_drop_active = false;
    // Right-drag orbit, middle-drag pan or wheel zoom owns the pointer.
    bool right_down = false;
    bool middle_down = false;
    bool wheel_active = false;
    // Gizmo hover or manipulation evaluated after its submission this frame.
    bool gizmo_owns_pointer = false;
};

// Only the frame of a fresh left press can pick, so a gesture that began
// elsewhere keeps ownership through release and cannot pick on entering the
// image. nullopt means no pick; it is never a background result.
[[nodiscard]] std::optional<ViewportTexel>
admit_viewport_pick(const ViewportImageRegion& image, const ViewportPickInput& input) noexcept;

// An admitted pick reserves its intent before reading, then applies the result
// under the scene epoch current at the read. The reader returns nullopt when the
// frame is unavailable (selection preserved) and kNullEntity for real background.
// Returns whether the selection authority accepted the result. `toggle` (Cmd or Ctrl held) adds the
// entity to the selection or takes it out.
template <typename ReadPixel>
bool apply_viewport_pick(SelectionState& selection, const ecs::Registry& registry,
                         ViewportTexel texel, ReadPixel&& read_pixel, bool toggle = false) {
    const SelectionIntent intent = selection.begin_intent();
    const std::optional<ecs::Entity> result =
        std::forward<ReadPixel>(read_pixel)(texel.x, texel.y, intent.scene_epoch);
    return selection.apply_result(registry, intent, result, toggle);
}

} // namespace aurore::editor
