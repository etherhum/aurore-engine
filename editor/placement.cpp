#include "placement.hpp"

#include <aurore/core/logging.hpp>
#include <aurore/ecs/components.hpp>

#include <cmath>
#include <string>
#include <utility>

namespace aurore::editor {

namespace {

bool finite(const core::Vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finite(const core::Mat4& m) noexcept {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            if (!std::isfinite(m[column][row])) {
                return false;
            }
        }
    }
    return true;
}

// The point a homogeneous vector stands for; nullopt for w = 0 or a non-finite result.
std::optional<core::Vec3> dehomogenize(const glm::vec4& v) noexcept {
    if (!std::isfinite(v.w) || v.w == 0.0F) {
        return std::nullopt;
    }
    const core::Vec3 point = core::Vec3(v) / v.w;
    if (!finite(point)) {
        return std::nullopt;
    }
    return point;
}

AuthoringResult refuse(std::string message) {
    AURORE_LOG_ERROR("Editor", "{}", message);
    return AuthoringResult{.ok = false, .message = std::move(message)};
}

} // namespace

std::optional<CursorRay> cursor_ray(const ViewportImageRegion& image, ViewportPoint point,
                                    const core::Mat4& view, const core::Mat4& projection) noexcept {
    // The same admission as the pick: an available image and a point inside [min, max).
    if (!viewport_texel_at(image, point).has_value() || !finite(view) || !finite(projection)) {
        return std::nullopt;
    }
    // Double keeps the fractions inside [0, 1) exactly like viewport_texel_at's mapping.
    const double u = (static_cast<double>(point.x) - image.min.x) /
                     (static_cast<double>(image.max.x) - image.min.x);
    const double v = (static_cast<double>(point.y) - image.min.y) /
                     (static_cast<double>(image.max.y) - image.min.y);
    const auto ndc_x = static_cast<float>((u * 2.0) - 1.0);
    const auto ndc_y = static_cast<float>((v * 2.0) - 1.0);

    const core::Mat4 inverse_view_projection = glm::inverse(projection * view);
    const core::Mat4 inverse_view = glm::inverse(view);
    if (!finite(inverse_view_projection) || !finite(inverse_view)) {
        return std::nullopt;
    }
    const std::optional<core::Vec3> eye = dehomogenize(inverse_view[3]);
    const std::optional<core::Vec3> near_point =
        dehomogenize(inverse_view_projection * glm::vec4(ndc_x, ndc_y, 0.0F, 1.0F));
    const std::optional<core::Vec3> far_point =
        dehomogenize(inverse_view_projection * glm::vec4(ndc_x, ndc_y, 1.0F, 1.0F));
    if (!eye || !near_point || !far_point) {
        return std::nullopt;
    }
    const core::Vec3 span = *far_point - *near_point;
    const float length = glm::length(span);
    if (!std::isfinite(length) || !(length > 0.0F)) {
        return std::nullopt;
    }
    const core::Vec3 direction = span / length;
    if (!finite(direction)) {
        return std::nullopt;
    }
    return CursorRay{.origin = *eye, .direction = direction};
}

std::optional<DropPoint> drop_point(const CursorRay& ray, float orbit_distance) noexcept {
    if (!finite(ray.origin) || !finite(ray.direction)) {
        return std::nullopt;
    }
    if (ray.direction.y != 0.0F) {
        const float t = -ray.origin.y / ray.direction.y;
        if (std::isfinite(t) && t > 0.0F && t <= kPlacementGroundRange) {
            core::Vec3 position = ray.origin + ray.direction * t;
            position.y = 0.0F; // on the plane exactly, not up to rounding
            if (finite(position)) {
                return DropPoint{.position = position, .on_ground = true};
            }
        }
    }
    if (!std::isfinite(orbit_distance) || !(orbit_distance > 0.0F)) {
        return std::nullopt;
    }
    const core::Vec3 position = ray.origin + ray.direction * orbit_distance;
    if (!finite(position)) {
        return std::nullopt;
    }
    return DropPoint{.position = position, .on_ground = false};
}

std::optional<DropPoint> viewport_drop_point(const ViewportImageRegion& image, ViewportPoint point,
                                             const core::Mat4& view, const core::Mat4& projection,
                                             float orbit_distance) noexcept {
    const std::optional<CursorRay> ray = cursor_ray(image, point, view, projection);
    if (!ray) {
        return std::nullopt;
    }
    return drop_point(*ray, orbit_distance);
}

AuthoringResult assign_dropped_material(assets::AssetManager& manager, ecs::Registry& registry,
                                        EditHistory& history,
                                        std::optional<ecs::Entity> entity_under_drop,
                                        const assets::AssetId& material) {
    if (!entity_under_drop.has_value()) {
        return refuse("Material not assigned: the view under the cursor is not available");
    }
    if (*entity_under_drop == ecs::kNullEntity) {
        return refuse("Material not assigned: drop it on an entity");
    }
    if (!registry.valid(*entity_under_drop)) {
        return refuse("Material not assigned: the entity under the cursor no longer exists");
    }
    if (!registry.has<ecs::MeshRenderer>(*entity_under_drop)) {
        return refuse("Material not assigned: the entity has no mesh to shade");
    }
    return assign_material(manager, registry, history, *entity_under_drop, material);
}

} // namespace aurore::editor
