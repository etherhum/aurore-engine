#include "frame_selection.hpp"

#include <aurore/ecs/components.hpp>
#include <aurore/scene/hierarchy_components.hpp>
#include <aurore/scene/world_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <unordered_set>
#include <vector>

namespace aurore::editor {

namespace {

struct WorldBox {
    core::Vec3 min{std::numeric_limits<float>::infinity()};
    core::Vec3 max{-std::numeric_limits<float>::infinity()};
    bool any = false;
};

[[nodiscard]] bool is_finite(const core::Vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Adds the world-space box of the eight local corners. A single non-finite corner
// (a corrupt transform) discards this mesh's contribution instead of poisoning the union.
void add_mesh_bounds(WorldBox& box, const core::Mat4& world, const assets::MeshBounds& bounds) {
    std::array<core::Vec3, 8> corners{};
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const core::Vec3 local{(i & 1U) != 0U ? bounds.max.x : bounds.min.x,
                               (i & 2U) != 0U ? bounds.max.y : bounds.min.y,
                               (i & 4U) != 0U ? bounds.max.z : bounds.min.z};
        corners[i] = core::Vec3(world * glm::vec4(local, 1.0F));
        if (!is_finite(corners[i])) {
            return;
        }
    }
    for (const core::Vec3& corner : corners) {
        box.min = glm::min(box.min, corner);
        box.max = glm::max(box.max, corner);
    }
    box.any = true;
}

[[nodiscard]] std::uint64_t entity_key(ecs::Entity entity) noexcept {
    return (static_cast<std::uint64_t>(entity.generation) << 32U) | entity.index;
}

// Visits the entity and its descendants. An entity without a (valid) WorldTransform is
// skipped together with its subtree, matching propagate_world_transforms(), which never
// reaches below an entity lacking a Transform. `seen` guards a malformed hierarchy
// (KI-0016: drag-drop can currently create a parent cycle) against endless traversal.
[[nodiscard]] WorldBox subtree_box(const ecs::Registry& registry,
                                   const assets::AssetManager& asset_manager, ecs::Entity root) {
    WorldBox box;
    std::vector<ecs::Entity> pending{root};
    std::unordered_set<std::uint64_t> seen;
    while (!pending.empty()) {
        const ecs::Entity entity = pending.back();
        pending.pop_back();
        if (!registry.has<scene::WorldTransform>(entity) ||
            !seen.insert(entity_key(entity)).second) {
            continue;
        }
        if (registry.has<ecs::MeshRenderer>(entity)) {
            const auto& renderer = registry.get<ecs::MeshRenderer>(entity);
            const assets::MeshAsset* mesh = asset_manager.find(renderer.mesh);
            // The bounds of the sub-mesh the entity draws; an entity whose first_index selects
            // none (or whose asset is unloaded) contributes nothing, like an unmeasured mesh.
            const std::optional<assets::SubMesh> sub_mesh =
                mesh != nullptr ? assets::find_sub_mesh(*mesh, renderer.first_index) : std::nullopt;
            if (sub_mesh && sub_mesh->bounds.valid) {
                add_mesh_bounds(box, registry.get<scene::WorldTransform>(entity).matrix,
                                sub_mesh->bounds);
            }
        }
        if (registry.has<scene::Children>(entity)) {
            const auto& children = registry.get<scene::Children>(entity).children;
            pending.insert(pending.end(), children.begin(), children.end());
        }
    }
    return box;
}

[[nodiscard]] bool usable(const FrameCamera& camera) noexcept {
    constexpr float kPi = std::numbers::pi_v<float>;
    return std::isfinite(camera.vertical_fov_radians) && camera.vertical_fov_radians > 0.0F &&
           camera.vertical_fov_radians < kPi && std::isfinite(camera.aspect) &&
           camera.aspect > 0.0F && std::isfinite(camera.min_distance) &&
           std::isfinite(camera.max_distance) && camera.min_distance > 0.0F &&
           camera.min_distance <= camera.max_distance;
}

} // namespace

std::optional<FrameFit> frame_entity(const ecs::Registry& registry,
                                     const assets::AssetManager& asset_manager, ecs::Entity entity,
                                     const FrameCamera& camera) {
    if (!usable(camera) || !registry.valid(entity) ||
        !registry.has<scene::WorldTransform>(entity)) {
        return std::nullopt;
    }

    core::Vec3 center{};
    float radius = kFrameFallbackRadius;
    const WorldBox box = subtree_box(registry, asset_manager, entity);
    if (box.any) {
        center = 0.5F * (box.min + box.max);
        radius = 0.5F * glm::length(box.max - box.min);
    } else {
        center = core::Vec3(registry.get<scene::WorldTransform>(entity).matrix[3]);
        // A light has no mesh: a point light is framed by its range (the sphere it lights), a
        // directional light (whose marker keeps a camera-relative size) by the fallback radius.
        if (registry.has<ecs::Light>(entity)) {
            const ecs::Light& light = registry.get<ecs::Light>(entity);
            if (light.type == ecs::LightType::Point && std::isfinite(light.range) &&
                light.range > 0.0F) {
                radius = light.range;
            }
        }
    }

    return fit_sphere(center, radius, camera);
}

std::optional<FrameFit> fit_sphere(const core::Vec3& center, float radius,
                                   const FrameCamera& camera) {
    if (!usable(camera) || !is_finite(center) || !std::isfinite(radius) || radius < 0.0F) {
        return std::nullopt;
    }

    // The sphere must fit both the vertical and the horizontal field of view, so the
    // narrower one decides the distance.
    const float tan_half_vertical = std::tan(0.5F * camera.vertical_fov_radians);
    const float horizontal_fov = 2.0F * std::atan(tan_half_vertical * camera.aspect);
    const float half_fov = 0.5F * std::min(camera.vertical_fov_radians, horizontal_fov);
    const float distance = radius / std::sin(half_fov) * kFrameMargin;

    if (!std::isfinite(distance)) {
        return std::nullopt;
    }
    return FrameFit{.target = center,
                    .distance = std::clamp(distance, camera.min_distance, camera.max_distance)};
}

float orbit_zoom(float distance, float scroll_notches) noexcept {
    const float current = std::isfinite(distance)
                              ? std::clamp(distance, kOrbitMinDistance, kOrbitMaxDistance)
                              : kOrbitMinDistance;
    if (!std::isfinite(scroll_notches)) {
        return current;
    }
    const float step = kOrbitZoomStep * std::max(1.0F, current / kOrbitZoomReference);
    return std::clamp(current - (scroll_notches * step), kOrbitMinDistance, kOrbitMaxDistance);
}

} // namespace aurore::editor
