#include "preview_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <limits>
#include <numbers>
#include <utility>

namespace aurore::editor {

namespace {

using Vec3 = core::Vec3;

constexpr std::uint32_t kSphereSegments = 32;
constexpr std::uint32_t kSphereRings = 16;
constexpr float kSphereRadius = 0.5F;

void set_bounds(MarkerGeometry& geometry) {
    Vec3 low{std::numeric_limits<float>::infinity()};
    Vec3 high{-std::numeric_limits<float>::infinity()};
    for (const auto& p : geometry.positions) {
        low = glm::min(low, Vec3{p[0], p[1], p[2]});
        high = glm::max(high, Vec3{p[0], p[1], p[2]});
    }
    geometry.bounds = assets::MeshBounds{.min = low, .max = high, .valid = true};
}

void add_vertex(MarkerGeometry& geometry, const Vec3& position, const Vec3& normal,
                const std::array<float, 2>& uv, const Vec3& tangent, float handedness) {
    geometry.positions.push_back({position.x, position.y, position.z});
    geometry.attributes.push_back(
        assets::MeshAttributeVertex{.normal = {normal.x, normal.y, normal.z},
                                    .uv = {uv[0], uv[1]},
                                    .tangent = {tangent.x, tangent.y, tangent.z, handedness}});
}

MarkerGeometry build_sphere() {
    constexpr float kPi = std::numbers::pi_v<float>;
    MarkerGeometry geometry;
    // Ring r runs from the +Y pole (r = 0) to the -Y pole; the seam column is duplicated.
    for (std::uint32_t ring = 0; ring <= kSphereRings; ++ring) {
        const float v = static_cast<float>(ring) / static_cast<float>(kSphereRings);
        const float theta = kPi * v;
        for (std::uint32_t segment = 0; segment <= kSphereSegments; ++segment) {
            const float u = static_cast<float>(segment) / static_cast<float>(kSphereSegments);
            const float phi = 2.0F * kPi * u;
            const Vec3 normal{std::sin(theta) * std::cos(phi), std::cos(theta),
                              std::sin(theta) * std::sin(phi)};
            // Direction of increasing u; stays finite and unit at the poles. The bitangent
            // cross(normal, tangent) * -1 points toward the north pole (decreasing v).
            const Vec3 tangent{-std::sin(phi), 0.0F, std::cos(phi)};
            add_vertex(geometry, kSphereRadius * normal, normal, {u, v}, tangent, -1.0F);
        }
    }
    const auto at = [](std::uint32_t ring, std::uint32_t segment) {
        return ring * (kSphereSegments + 1) + segment;
    };
    const auto position = [&](std::uint32_t index) {
        const auto& p = geometry.positions[index];
        return Vec3{p[0], p[1], p[2]};
    };
    // Orients a triangle so its geometric normal faces away from the origin.
    const auto triangle = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        const Vec3 pa = position(a);
        const Vec3 pb = position(b);
        const Vec3 pc = position(c);
        if (glm::dot(glm::cross(pb - pa, pc - pa), pa + pb + pc) < 0.0F) {
            std::swap(b, c);
        }
        geometry.indices.insert(geometry.indices.end(), {a, b, c});
    };
    for (std::uint32_t ring = 0; ring < kSphereRings; ++ring) {
        for (std::uint32_t segment = 0; segment < kSphereSegments; ++segment) {
            const std::uint32_t a = at(ring, segment);
            const std::uint32_t b = at(ring + 1, segment);
            const std::uint32_t c = at(ring + 1, segment + 1);
            const std::uint32_t d = at(ring, segment + 1);
            // The quad touching a pole has one degenerate triangle: skip it.
            if (ring + 1 != kSphereRings) {
                triangle(a, b, c);
            }
            if (ring != 0) {
                triangle(a, c, d);
            }
        }
    }
    set_bounds(geometry);
    return geometry;
}

MarkerGeometry build_quad() {
    MarkerGeometry geometry;
    const Vec3 normal{0.0F, 0.0F, 1.0F};
    const Vec3 tangent{1.0F, 0.0F, 0.0F};
    // cross(+Z, +X) = +Y is image-up, correct for v increasing downward: w = +1.
    add_vertex(geometry, {-0.5F, 0.5F, 0.0F}, normal, {0.0F, 0.0F}, tangent, 1.0F);  // top-left
    add_vertex(geometry, {0.5F, 0.5F, 0.0F}, normal, {1.0F, 0.0F}, tangent, 1.0F);   // top-right
    add_vertex(geometry, {-0.5F, -0.5F, 0.0F}, normal, {0.0F, 1.0F}, tangent, 1.0F); // bottom-left
    add_vertex(geometry, {0.5F, -0.5F, 0.0F}, normal, {1.0F, 1.0F}, tangent, 1.0F);  // bottom-right
    geometry.indices = {0, 2, 3, 0, 3, 1};
    set_bounds(geometry);
    return geometry;
}

} // namespace

const MarkerGeometry& preview_sphere_geometry() {
    static const MarkerGeometry geometry = build_sphere();
    return geometry;
}

const MarkerGeometry& preview_quad_geometry() {
    static const MarkerGeometry geometry = build_quad();
    return geometry;
}

} // namespace aurore::editor
