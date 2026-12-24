#include "viewport_pick.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace aurore::editor {

namespace {
bool finite(ViewportPoint point) noexcept {
    return std::isfinite(point.x) && std::isfinite(point.y);
}
} // namespace

float viewport_density(float framebuffer_scale, bool half_resolution) noexcept {
    const float scale =
        std::isfinite(framebuffer_scale) && framebuffer_scale > 0.0F ? framebuffer_scale : 1.0F;
    return half_resolution ? scale * 0.5F : scale;
}

std::optional<ViewportLayout>
viewport_layout(ViewportPoint available, std::optional<RenderSize> fixed, float density) noexcept {
    constexpr double kMaxDimension = std::numeric_limits<int>::max();
    if (!finite(available) || available.x < 1.0F || available.y < 1.0F ||
        available.x > kMaxDimension || available.y > kMaxDimension) {
        return std::nullopt;
    }
    if (!fixed) {
        // Whole pixels, and an item of exactly their size: one texel is one pixel of the display
        // at full density.
        const double width = std::floor(static_cast<double>(available.x) * density);
        const double height = std::floor(static_cast<double>(available.y) * density);
        if (!(width >= 1.0) || !(height >= 1.0) || width > kMaxDimension ||
            height > kMaxDimension) {
            return std::nullopt;
        }
        return ViewportLayout{
            .render = {static_cast<int>(width), static_cast<int>(height)},
            .offset = {},
            .display = {static_cast<float>(width / density), static_cast<float>(height / density)}};
    }
    if (fixed->width <= 0 || fixed->height <= 0 || fixed->width > kMaxRenderDimension ||
        fixed->height > kMaxRenderDimension) {
        return std::nullopt;
    }
    const double scale = std::min(static_cast<double>(available.x) / fixed->width,
                                  static_cast<double>(available.y) / fixed->height);
    const ViewportPoint display{static_cast<float>(scale * fixed->width),
                                static_cast<float>(scale * fixed->height)};
    return ViewportLayout{
        .render = *fixed,
        .offset = {(available.x - display.x) * 0.5F, (available.y - display.y) * 0.5F},
        .display = display};
}

bool viewport_image_available(const ViewportImageRegion& image) noexcept {
    if (!image.visible || image.width == 0 || image.height == 0 || !finite(image.min) ||
        !finite(image.max)) {
        return false;
    }
    const float displayed_width = image.max.x - image.min.x;
    const float displayed_height = image.max.y - image.min.y;
    return std::isfinite(displayed_width) && std::isfinite(displayed_height) &&
           displayed_width > 0.0F && displayed_height > 0.0F;
}

bool same_viewport_image(const ViewportImageRegion& lhs, const ViewportImageRegion& rhs) noexcept {
    return lhs.min.x == rhs.min.x && lhs.min.y == rhs.min.y && lhs.max.x == rhs.max.x &&
           lhs.max.y == rhs.max.y && lhs.width == rhs.width && lhs.height == rhs.height &&
           lhs.visible == rhs.visible;
}

std::optional<ViewportTexel> viewport_texel_at(const ViewportImageRegion& image,
                                               ViewportPoint point) noexcept {
    if (!viewport_image_available(image) || !finite(point) || !(point.x >= image.min.x) ||
        !(point.x < image.max.x) || !(point.y >= image.min.y) || !(point.y < image.max.y)) {
        return std::nullopt;
    }

    // Float differences are exact in double; mapping in double keeps the floor
    // from landing on the extent for a point strictly inside the item.
    const double displayed_width = static_cast<double>(image.max.x) - image.min.x;
    const double displayed_height = static_cast<double>(image.max.y) - image.min.y;
    const double texel_x = std::floor((static_cast<double>(point.x) - image.min.x) /
                                      displayed_width * static_cast<double>(image.width));
    const double texel_y = std::floor((static_cast<double>(point.y) - image.min.y) /
                                      displayed_height * static_cast<double>(image.height));
    if (!(texel_x >= 0.0) || !(texel_x < static_cast<double>(image.width)) || !(texel_y >= 0.0) ||
        !(texel_y < static_cast<double>(image.height))) {
        return std::nullopt;
    }
    return ViewportTexel{.x = static_cast<std::uint32_t>(texel_x),
                         .y = static_cast<std::uint32_t>(texel_y)};
}

std::optional<ViewportTexel> admit_viewport_pick(const ViewportImageRegion& image,
                                                 const ViewportPickInput& input) noexcept {
    if (!input.left_pressed || !input.image_item_hovered || input.drag_drop_active ||
        input.right_down || input.middle_down || input.wheel_active || input.gizmo_owns_pointer) {
        return std::nullopt;
    }
    return viewport_texel_at(image, input.press_position);
}

} // namespace aurore::editor
