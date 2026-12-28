#include "frame_selection.hpp"

#include <aurore/core/math.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/world_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <unordered_set>
#include <vector>

#include "light_outline.hpp"

namespace aurore::editor {

namespace {

struct WorldBox {
    core::Vec3 min{std::numeric_limits<float>::infinity()};
    core::Vec3 max{-std::numeric_limits<float>::infinity()};
    bool any = false;
};

[[nodiscard]] BoxCorners corners_of(const core::Vec3& min, const core::Vec3& max) {
    BoxCorners corners{};
    for (std::size_t i = 0; i < corners.size(); ++i) {
        corners[i] = {(i & 1U) != 0U ? max.x : min.x, (i & 2U) != 0U ? max.y : min.y,
                      (i & 4U) != 0U ? max.z : min.z};
    }
    return corners;
}

// The corners of the mesh that the entity draws. The bounds are those of its sub-mesh, or of the
// whole model in a pose; an entity
// whose first_index selects none, or whose asset is not loaded, has none. nullopt too when a corner
// is not finite (a corrupt transform), so that it does not poison a union.
[[nodiscard]] std::optional<BoxCorners> mesh_corners(const ecs::Registry& registry,
                                                     const editor::SceneAssets& scene_assets,
                                                     ecs::Entity entity,
                                                     std::span<const PosedModel> poses) {
    if (!registry.has<world::MeshRenderer>(entity)) {
        return std::nullopt;
    }
    const auto& renderer = registry.get<world::MeshRenderer>(entity);
    const assets::MeshAsset* mesh = scene_assets.find(renderer.mesh);
    const std::optional<assets::SubMesh> sub_mesh =
        mesh != nullptr ? assets::find_sub_mesh(*mesh, renderer.first_index) : std::nullopt;
    if (!sub_mesh || !sub_mesh->bounds.valid) {
        return std::nullopt;
    }
    const core::Mat4& world = registry.get<world::WorldTransform>(entity).matrix;
    const PosedModel* const pose = pose_of(registry, poses, entity);
    BoxCorners corners = pose != nullptr && !pose->bounds.empty()
                             ? corners_of(pose->bounds.min, pose->bounds.max)
                             : corners_of(sub_mesh->bounds.min, sub_mesh->bounds.max);
    for (core::Vec3& corner : corners) {
        corner = core::Vec3(world * glm::vec4(corner, 1.0F));
        if (!core::is_finite(corner)) {
            return std::nullopt;
        }
    }
    return corners;
}

void add(WorldBox& box, std::span<const core::Vec3> points) {
    for (const core::Vec3& point : points) {
        box.min = glm::min(box.min, point);
        box.max = glm::max(box.max, point);
        box.any = true;
    }
}

[[nodiscard]] std::uint64_t entity_key(ecs::Entity entity) noexcept {
    return (static_cast<std::uint64_t>(entity.generation) << 32U) | entity.index;
}

// Visits the entity and its descendants. An entity without a (valid) WorldTransform is
// skipped together with its subtree, matching propagate_world_transforms(), which never
// reaches below an entity lacking a Transform. `seen` guards a malformed hierarchy
// (KI-0016: drag-drop can currently create a parent cycle) against endless traversal.
[[nodiscard]] WorldBox subtree_box(const ecs::Registry& registry,
                                   const editor::SceneAssets& scene_assets, ecs::Entity root,
                                   std::span<const PosedModel> poses) {
    WorldBox box;
    std::vector<ecs::Entity> pending{root};
    std::unordered_set<std::uint64_t> seen;
    while (!pending.empty()) {
        const ecs::Entity entity = pending.back();
        pending.pop_back();
        if (!registry.has<world::WorldTransform>(entity) ||
            !seen.insert(entity_key(entity)).second) {
            continue;
        }
        if (const auto corners = mesh_corners(registry, scene_assets, entity, poses)) {
            add(box, *corners);
        }
        if (registry.has<world::Children>(entity)) {
            const auto& children = registry.get<world::Children>(entity).children;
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

struct Sphere {
    core::Vec3 center{};
    float radius = kFrameFallbackRadius;
};

// What framing shows of one entity.
[[nodiscard]] Sphere entity_sphere(const ecs::Registry& registry, const WorldBox& box,
                                   ecs::Entity entity) {
    if (box.any) {
        return {.center = 0.5F * (box.min + box.max),
                .radius = 0.5F * glm::length(box.max - box.min)};
    }
    Sphere sphere{.center = core::Vec3(registry.get<world::WorldTransform>(entity).matrix[3])};
    // A light has no mesh: a point light is framed by its range (the sphere it lights), a spot by
    // its cone, a directional light (whose marker keeps a camera-relative size) by the fallback
    // radius.
    if (registry.has<world::Light>(entity)) {
        const world::Light& light = registry.get<world::Light>(entity);
        if (light.type == world::LightType::Point && std::isfinite(light.range) &&
            light.range > 0.0F) {
            sphere.radius = light.range;
        }
        if (const std::optional<LitSphere> cone =
                spot_bounds(light, registry.get<world::WorldTransform>(entity).matrix)) {
            sphere = {.center = cone->center, .radius = cone->radius};
        }
    }
    return sphere;
}

} // namespace

std::optional<FrameFit> frame_entity(const ecs::Registry& registry,
                                     const editor::SceneAssets& scene_assets, ecs::Entity entity,
                                     const FrameCamera& camera, std::span<const PosedModel> poses) {
    return frame_entities(registry, scene_assets, std::span(&entity, 1), camera, poses);
}

std::optional<FrameFit> frame_entities(const ecs::Registry& registry,
                                       const editor::SceneAssets& scene_assets,
                                       std::span<const ecs::Entity> entities,
                                       const FrameCamera& camera,
                                       std::span<const PosedModel> poses) {
    WorldBox all;
    std::optional<FrameFit> fit;
    std::size_t framed = 0;
    for (const ecs::Entity entity : entities) {
        if (!registry.valid(entity) || !registry.has<world::WorldTransform>(entity)) {
            continue;
        }
        const WorldBox box = subtree_box(registry, scene_assets, entity, poses);
        const Sphere sphere = entity_sphere(registry, box, entity);
        const std::optional<FrameFit> own = fit_sphere(sphere.center, sphere.radius, camera);
        if (!own) {
            continue;
        }
        fit = own;
        ++framed;
        const std::array<core::Vec3, 2> extent =
            box.any ? std::array{box.min, box.max}
                    : std::array{sphere.center - sphere.radius, sphere.center + sphere.radius};
        add(all, extent);
    }
    if (framed > 1) {
        return fit_sphere(0.5F * (all.min + all.max), 0.5F * glm::length(all.max - all.min),
                          camera);
    }
    return fit;
}

std::optional<BoxCorners> selection_box(const ecs::Registry& registry,
                                        const editor::SceneAssets& scene_assets, ecs::Entity entity,
                                        std::span<const PosedModel> poses) {
    if (!registry.valid(entity) || !registry.has<world::WorldTransform>(entity)) {
        return std::nullopt;
    }
    if (const auto corners = mesh_corners(registry, scene_assets, entity, poses)) {
        return corners;
    }
    if (const WorldBox box = subtree_box(registry, scene_assets, entity, poses); box.any) {
        return corners_of(box.min, box.max);
    }
    const core::Vec3 center(registry.get<world::WorldTransform>(entity).matrix[3]);
    if (!core::is_finite(center)) {
        return std::nullopt;
    }
    return corners_of(center - kPointBoxHalfSize, center + kPointBoxHalfSize);
}

std::optional<FrameFit> fit_sphere(const core::Vec3& center, float radius,
                                   const FrameCamera& camera) {
    if (!usable(camera) || !core::is_finite(center) || !std::isfinite(radius) || radius < 0.0F) {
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
