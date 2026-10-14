#include "viewport_pick.hpp"

#include <cmath>

namespace aurore::editor {

namespace {
bool finite(ViewportPoint point) noexcept {
    return std::isfinite(point.x) && std::isfinite(point.y);
}
} // namespace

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
