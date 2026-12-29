#include "light_marker.hpp"

#include <aurore/ecs/view.hpp>
#include <aurore/world/world_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <numbers>
#include <optional>
#include <utility>

#include "builtin_assets.hpp"

namespace aurore::editor {

namespace {

using Vec3 = core::Vec3;

// Collects vertices and triangles. A triangle is oriented so its geometric normal faces the
// `outward` hint, which makes the winding counter-clockwise seen from outside without hand-derived
// vertex orders.
class MarkerBuilder {
public:
    std::uint32_t vertex(const Vec3& position, const Vec3& normal) {
        geometry_.positions.push_back({position.x, position.y, position.z});
        // Unlit markers have no texture and no basis: a zero tangent.
        geometry_.attributes.push_back(
            assets::MeshAttributeVertex{.normal = {normal.x, normal.y, normal.z},
                                        .uv = {0.0F, 0.0F},
                                        .tangent = {0.0F, 0.0F, 0.0F, 0.0F}});
        const Vec3 low = glm::min(bounds_min_, position);
        const Vec3 high = glm::max(bounds_max_, position);
        bounds_min_ = low;
        bounds_max_ = high;
        return static_cast<std::uint32_t>(geometry_.positions.size() - 1);
    }

    void triangle(std::uint32_t a, std::uint32_t b, std::uint32_t c, const Vec3& outward) {
        const Vec3 pa = position(a);
        const Vec3 pb = position(b);
        const Vec3 pc = position(c);
        if (glm::dot(glm::cross(pb - pa, pc - pa), outward) < 0.0F) {
            std::swap(b, c);
        }
        geometry_.indices.insert(geometry_.indices.end(), {a, b, c});
    }

    [[nodiscard]] Vec3 position(std::uint32_t index) const {
        const auto& p = geometry_.positions[index];
        return {p[0], p[1], p[2]};
    }

    MarkerGeometry finish() {
        geometry_.bounds =
            assets::MeshBounds{.min = bounds_min_, .max = bounds_max_, .valid = true};
        return std::move(geometry_);
    }

private:
    MarkerGeometry geometry_;
    Vec3 bounds_min_{std::numeric_limits<float>::infinity()};
    Vec3 bounds_max_{-std::numeric_limits<float>::infinity()};
};

constexpr std::uint32_t kSphereSegments = 16;
constexpr std::uint32_t kSphereRings = 10;
constexpr float kSphereRadius = 0.5F;

MarkerGeometry build_sphere() {
    constexpr float kPi = std::numbers::pi_v<float>;
    MarkerBuilder builder;
    // Ring r runs from the +Y pole (r = 0) to the -Y pole; the seam column is duplicated.
    std::vector<std::uint32_t> grid;
    grid.reserve((kSphereRings + 1) * (kSphereSegments + 1));
    for (std::uint32_t ring = 0; ring <= kSphereRings; ++ring) {
        const float theta = kPi * static_cast<float>(ring) / static_cast<float>(kSphereRings);
        for (std::uint32_t segment = 0; segment <= kSphereSegments; ++segment) {
            const float phi =
                2.0F * kPi * static_cast<float>(segment) / static_cast<float>(kSphereSegments);
            const Vec3 normal{std::sin(theta) * std::cos(phi), std::cos(theta),
                              std::sin(theta) * std::sin(phi)};
            grid.push_back(builder.vertex(kSphereRadius * normal, normal));
        }
    }
    const auto at = [&](std::uint32_t ring, std::uint32_t segment) {
        return grid[ring * (kSphereSegments + 1) + segment];
    };
    for (std::uint32_t ring = 0; ring < kSphereRings; ++ring) {
        for (std::uint32_t segment = 0; segment < kSphereSegments; ++segment) {
            const std::uint32_t a = at(ring, segment);
            const std::uint32_t b = at(ring + 1, segment);
            const std::uint32_t c = at(ring + 1, segment + 1);
            const std::uint32_t d = at(ring, segment + 1);
            // The quad touching a pole has one degenerate triangle: skip it.
            if (ring + 1 != kSphereRings) {
                builder.triangle(a, b, c,
                                 builder.position(a) + builder.position(b) + builder.position(c));
            }
            if (ring != 0) {
                builder.triangle(a, c, d,
                                 builder.position(a) + builder.position(c) + builder.position(d));
            }
        }
    }
    return builder.finish();
}

constexpr std::uint32_t kArrowSegments = 12;
constexpr float kShaftRadius = 0.05F;
constexpr float kHeadRadius = 0.16F;
constexpr float kShaftLength = 0.68F; // the head runs from here to the tip at -1

MarkerGeometry build_arrow() {
    constexpr float kPi = std::numbers::pi_v<float>;
    MarkerBuilder builder;
    const auto circle = [](float radius, float z, std::uint32_t segment) {
        const float phi =
            2.0F * kPi * static_cast<float>(segment) / static_cast<float>(kArrowSegments);
        return Vec3{radius * std::cos(phi), radius * std::sin(phi), z};
    };
    const auto radial = [](const Vec3& p) { return glm::normalize(Vec3{p.x, p.y, 0.0F}); };
    const Vec3 back{0.0F, 0.0F, 1.0F}; // faces the tail

    // Shaft side, the tail cap, the head's back (an annulus) and the head's cone side.
    std::vector<std::uint32_t> tail;
    std::vector<std::uint32_t> shaft_end;
    std::vector<std::uint32_t> head_base;
    for (std::uint32_t s = 0; s <= kArrowSegments; ++s) {
        const Vec3 near_ring = circle(kShaftRadius, 0.0F, s);
        const Vec3 far_ring = circle(kShaftRadius, -kShaftLength, s);
        tail.push_back(builder.vertex(near_ring, radial(near_ring)));
        shaft_end.push_back(builder.vertex(far_ring, radial(far_ring)));
    }
    for (std::uint32_t s = 0; s < kArrowSegments; ++s) {
        const std::uint32_t a = tail[s];
        const std::uint32_t b = shaft_end[s];
        const std::uint32_t c = shaft_end[s + 1];
        const std::uint32_t d = tail[s + 1];
        const Vec3 outward = builder.position(a) + builder.position(c);
        builder.triangle(a, b, c, Vec3{outward.x, outward.y, 0.0F});
        builder.triangle(a, c, d, Vec3{outward.x, outward.y, 0.0F});
    }

    const std::uint32_t tail_center = builder.vertex({0.0F, 0.0F, 0.0F}, back);
    for (std::uint32_t s = 0; s < kArrowSegments; ++s) {
        const Vec3 p0 = circle(kShaftRadius, 0.0F, s);
        const Vec3 p1 = circle(kShaftRadius, 0.0F, s + 1);
        builder.triangle(tail_center, builder.vertex(p0, back), builder.vertex(p1, back), back);
    }

    for (std::uint32_t s = 0; s <= kArrowSegments; ++s) {
        head_base.push_back(builder.vertex(circle(kHeadRadius, -kShaftLength, s), back));
    }
    for (std::uint32_t s = 0; s < kArrowSegments; ++s) {
        const Vec3 inner0 = circle(kShaftRadius, -kShaftLength, s);
        const Vec3 inner1 = circle(kShaftRadius, -kShaftLength, s + 1);
        const std::uint32_t i0 = builder.vertex(inner0, back);
        const std::uint32_t i1 = builder.vertex(inner1, back);
        builder.triangle(i0, head_base[s], head_base[s + 1], back);
        builder.triangle(i0, head_base[s + 1], i1, back);
    }

    // The cone side: its own vertices with outward-slanting normals.
    constexpr float kHeadLength = 1.0F - kShaftLength;
    const Vec3 tip{0.0F, 0.0F, -1.0F};
    for (std::uint32_t s = 0; s < kArrowSegments; ++s) {
        const Vec3 p0 = circle(kHeadRadius, -kShaftLength, s);
        const Vec3 p1 = circle(kHeadRadius, -kShaftLength, s + 1);
        const auto slanted = [&](const Vec3& p) {
            return glm::normalize(
                Vec3{radial(p).x * kHeadLength, radial(p).y * kHeadLength, -kHeadRadius});
        };
        const std::uint32_t a = builder.vertex(p0, slanted(p0));
        const std::uint32_t b = builder.vertex(p1, slanted(p1));
        const std::uint32_t c = builder.vertex(tip, slanted(0.5F * (p0 + p1)));
        const Vec3 mid = 0.5F * (p0 + p1);
        builder.triangle(a, b, c, Vec3{mid.x, mid.y, -0.5F * kHeadRadius});
    }
    return builder.finish();
}

constexpr float kConeRadius = 0.32F;
constexpr float kConeLength = 0.8F;
constexpr std::uint32_t kConeSegments = 20;

MarkerGeometry build_cone() {
    constexpr float kPi = std::numbers::pi_v<float>;
    MarkerBuilder builder;
    const auto rim = [](float step) {
        const float phi = 2.0F * kPi * step / static_cast<float>(kConeSegments);
        return Vec3{kConeRadius * std::cos(phi), kConeRadius * std::sin(phi), -kConeLength};
    };
    // Perpendicular to the side through `p`, away from the axis.
    const auto slanted = [](const Vec3& p) {
        return glm::normalize(
            Vec3{p.x * kConeLength, p.y * kConeLength, kConeRadius * kConeRadius});
    };
    const Vec3 front{0.0F, 0.0F, -1.0F};
    const std::uint32_t center = builder.vertex({0.0F, 0.0F, -kConeLength}, front);
    for (std::uint32_t s = 0; s < kConeSegments; ++s) {
        const auto step = static_cast<float>(s);
        const Vec3 p0 = rim(step);
        const Vec3 p1 = rim(step + 1.0F);
        const Vec3 side = slanted(rim(step + 0.5F));
        builder.triangle(builder.vertex({0.0F, 0.0F, 0.0F}, side), builder.vertex(p0, slanted(p0)),
                         builder.vertex(p1, slanted(p1)), side);
        builder.triangle(center, builder.vertex(p0, front), builder.vertex(p1, front), front);
    }
    return builder.finish();
}

[[nodiscard]] core::Mat4 marker_rotation(const core::Mat4& world) {
    const std::optional<Vec3> forward = light_direction(world);
    if (!forward) {
        return core::Mat4{1.0F};
    }
    const Vec3 up = std::abs(forward->y) > 0.99F ? Vec3{1.0F, 0.0F, 0.0F} : Vec3{0.0F, 1.0F, 0.0F};
    return glm::mat4_cast(glm::quatLookAt(*forward, up));
}

} // namespace

const MarkerGeometry& point_marker_geometry() {
    static const MarkerGeometry geometry = build_sphere();
    return geometry;
}

const MarkerGeometry& directional_marker_geometry() {
    static const MarkerGeometry geometry = build_arrow();
    return geometry;
}

const MarkerGeometry& spot_marker_geometry() {
    static const MarkerGeometry geometry = build_cone();
    return geometry;
}

core::Mat4 light_marker_model(world::LightType type, const core::Mat4& world,
                              const core::Vec3& camera_position) {
    const Vec3 position{world[3]};
    const float scale =
        std::max(glm::length(position - camera_position) * kMarkerSizePerMeter, kMinMarkerScale);
    core::Mat4 model = glm::translate(core::Mat4{1.0F}, position);
    if (type != world::LightType::Point) {
        model *= marker_rotation(world);
    }
    return glm::scale(model, Vec3{scale});
}

void append_light_marker_draws(ecs::Registry& registry, const editor::SceneAssets& assets,
                               const core::Vec3& camera_position, const DrawMaterial& material,
                               std::vector<scene_renderer::Draw>& out,
                               const std::optional<TurnedSun>& turned_sun) {
    // In the order of world::LightType.
    const std::array<const assets::MeshAsset*, 3> meshes{
        assets.find(builtin_directional_marker_id()), assets.find(builtin_point_marker_id()),
        assets.find(builtin_spot_marker_id())};
    for (auto [entity, transform, light] : ecs::View<world::Transform, world::Light>(registry)) {
        static_cast<void>(transform);
        if (!registry.has<world::WorldTransform>(entity)) {
            continue;
        }
        const assets::MeshAsset* mesh = meshes.at(static_cast<std::size_t>(light.type));
        if (mesh == nullptr) {
            continue;
        }
        core::Mat4 world = registry.get<world::WorldTransform>(entity).matrix;
        if (turned_sun.has_value() && turned_sun->entity == entity) {
            const glm::vec4 place = world[3];
            world = glm::mat4_cast(turned_sun->rotation);
            world[3] = place;
        }
        const core::Mat4 model = light_marker_model(light.type, world, camera_position);
        // A non-finite world transform (a corrupt scene value) draws nothing rather than poison
        // the instance buffer.
        if (!std::isfinite(model[3][0]) || !std::isfinite(model[3][1]) ||
            !std::isfinite(model[3][2]) || !std::isfinite(model[0][0])) {
            continue;
        }

        scene_renderer::Draw draw;
        draw.position_buffer = mesh->vertex_buffer;
        draw.attribute_buffer = mesh->attribute_buffer;
        draw.index_buffer = mesh->index_buffer;
        draw.first_index = 0;
        draw.index_count = mesh->index_count;
        draw.bounds = draw_bounds(mesh->bounds);
        draw.model = model;
        const auto channel = [](float value) {
            return std::isfinite(value) ? std::clamp(value, kMinMarkerChannel, 1.0F)
                                        : kMinMarkerChannel;
        };
        draw.color = {channel(light.color[0]), channel(light.color[1]), channel(light.color[2]),
                      1.0F};
        draw.entity_index = entity.index;
        draw.entity_generation = entity.generation;
        draw.flags = scene_renderer::kInstanceFlagUnlit;
        draw.casts_shadow = false;
        draw.material_index = material.material_index;
        draw.bindless_texture_index = material.bindless_texture_index;
        out.push_back(draw);
    }
}

} // namespace aurore::editor
