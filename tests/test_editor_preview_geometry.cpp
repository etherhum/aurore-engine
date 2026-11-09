#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/geometric.hpp>
#include <limits>

#include "../editor/builtin_assets.hpp"
#include "../editor/preview_geometry.hpp"

using aurore::core::Vec3;
using aurore::editor::MarkerGeometry;
using aurore::editor::preview_quad_geometry;
using aurore::editor::preview_sphere_geometry;
using Catch::Approx;

namespace {

Vec3 position(const MarkerGeometry& g, std::size_t i) {
    return {g.positions[i][0], g.positions[i][1], g.positions[i][2]};
}
Vec3 normal(const MarkerGeometry& g, std::size_t i) {
    const auto& n = g.attributes[i].normal;
    return {n[0], n[1], n[2]};
}
Vec3 tangent(const MarkerGeometry& g, std::size_t i) {
    const auto& t = g.attributes[i].tangent;
    return {t[0], t[1], t[2]};
}

// The glTF bitangent: cross(normal, tangent.xyz) * tangent.w.
Vec3 bitangent(const MarkerGeometry& g, std::size_t i) {
    return glm::cross(normal(g, i), tangent(g, i)) * g.attributes[i].tangent[3];
}

// Geometric normal (unnormalized, length = 2 * area) of the triangle starting at index `t`.
Vec3 face_normal(const MarkerGeometry& g, std::size_t t) {
    const Vec3 a = position(g, g.indices[t]);
    const Vec3 b = position(g, g.indices[t + 1]);
    const Vec3 c = position(g, g.indices[t + 2]);
    return glm::cross(b - a, c - a);
}

void check_well_formed(const MarkerGeometry& g) {
    REQUIRE(g.positions.size() == g.attributes.size());
    REQUIRE(g.indices.size() % 3 == 0);
    for (const std::uint32_t index : g.indices) {
        REQUIRE(index < g.positions.size());
    }
    for (std::size_t i = 0; i < g.positions.size(); ++i) {
        CHECK(glm::length(normal(g, i)) == Approx(1.0F).margin(1e-5F));
        CHECK(glm::length(tangent(g, i)) == Approx(1.0F).margin(1e-5F));
        CHECK(std::abs(glm::dot(normal(g, i), tangent(g, i))) < 1e-5F);
        CHECK(std::abs(g.attributes[i].tangent[3]) == 1.0F);
        CHECK(g.attributes[i].uv[0] >= 0.0F);
        CHECK(g.attributes[i].uv[0] <= 1.0F);
        CHECK(g.attributes[i].uv[1] >= 0.0F);
        CHECK(g.attributes[i].uv[1] <= 1.0F);
    }
}

void check_bounds_are_extents(const MarkerGeometry& g) {
    REQUIRE(g.bounds.valid);
    Vec3 low{std::numeric_limits<float>::infinity()};
    Vec3 high{-std::numeric_limits<float>::infinity()};
    for (std::size_t i = 0; i < g.positions.size(); ++i) {
        low = glm::min(low, position(g, i));
        high = glm::max(high, position(g, i));
    }
    CHECK(g.bounds.min == low);
    CHECK(g.bounds.max == high);
}

} // namespace

TEST_CASE("preview sphere is a well-formed unit-attribute mesh", "[editor][preview]") {
    const MarkerGeometry& g = preview_sphere_geometry();

    check_well_formed(g);
    check_bounds_are_extents(g);
    for (std::size_t i = 0; i < g.positions.size(); ++i) {
        CHECK(glm::length(position(g, i)) == Approx(0.5F).margin(1e-5F));
    }
    CHECK(g.bounds.max.y == Approx(0.5F));
    CHECK(g.bounds.min.y == Approx(-0.5F));
}

TEST_CASE("preview sphere is closed, outward facing and close to the true area",
          "[editor][preview]") {
    const MarkerGeometry& g = preview_sphere_geometry();

    double area = 0.0;
    for (std::size_t t = 0; t < g.indices.size(); t += 3) {
        const Vec3 face = face_normal(g, t);
        const Vec3 average =
            normal(g, g.indices[t]) + normal(g, g.indices[t + 1]) + normal(g, g.indices[t + 2]);
        CHECK(glm::dot(face, average) > 0.0F);
        area += 0.5 * static_cast<double>(glm::length(face));
    }

    constexpr double kPi = 3.14159265358979323846;
    const double exact = 4.0 * kPi * 0.5 * 0.5;
    CHECK(area == Approx(exact).epsilon(0.03));
    // Tessellation only inscribes the sphere: never larger than the exact area.
    CHECK(area < exact);
}

TEST_CASE("preview sphere has no degenerate triangles", "[editor][preview]") {
    const MarkerGeometry& g = preview_sphere_geometry();

    for (std::size_t t = 0; t < g.indices.size(); t += 3) {
        CHECK(glm::length(face_normal(g, t)) > 1e-7F);
    }
}

TEST_CASE("preview sphere uv increases around +Y and downward from the north pole",
          "[editor][preview]") {
    const MarkerGeometry& g = preview_sphere_geometry();

    for (std::size_t i = 0; i < g.positions.size(); ++i) {
        const float v = g.attributes[i].uv[1];
        // v = 0 at the +Y pole, 1 at the -Y pole.
        CHECK(position(g, i).y == Approx(0.5F * std::cos(3.14159265F * v)).margin(1e-5F));
    }

    // The tangent follows increasing u: a step along it moves toward larger phi, and the
    // bitangent leads toward decreasing v (the north pole) away from the poles.
    for (std::size_t i = 0; i < g.positions.size(); ++i) {
        const float v = g.attributes[i].uv[1];
        if (v <= 0.0F || v >= 1.0F) {
            continue;
        }
        const Vec3 north = Vec3{0.0F, 1.0F, 0.0F};
        const Vec3 n = normal(g, i);
        const Vec3 toward_north = north - n * glm::dot(north, n);
        CHECK(glm::dot(bitangent(g, i), toward_north) > 0.0F);
    }
}

TEST_CASE("preview sphere tangent points along increasing u", "[editor][preview]") {
    const MarkerGeometry& g = preview_sphere_geometry();

    for (std::size_t i = 0; i < g.positions.size(); ++i) {
        const float u = g.attributes[i].uv[0];
        const float phi = 2.0F * 3.14159265F * u;
        // phi runs from +X toward +Z around +Y.
        const Vec3 expected{-std::sin(phi), 0.0F, std::cos(phi)};
        CHECK(glm::dot(tangent(g, i), expected) == Approx(1.0F).margin(1e-5F));
    }
}

TEST_CASE("preview quad is two +Z facing triangles with image-up bitangent", "[editor][preview]") {
    const MarkerGeometry& g = preview_quad_geometry();

    REQUIRE(g.positions.size() == 4);
    REQUIRE(g.indices.size() == 6);
    check_well_formed(g);
    check_bounds_are_extents(g);
    CHECK(g.bounds.min == Vec3{-0.5F, -0.5F, 0.0F});
    CHECK(g.bounds.max == Vec3{0.5F, 0.5F, 0.0F});

    for (std::size_t t = 0; t < g.indices.size(); t += 3) {
        const Vec3 face = face_normal(g, t);
        CHECK(face.x == Approx(0.0F).margin(1e-6F));
        CHECK(face.y == Approx(0.0F).margin(1e-6F));
        CHECK(face.z > 0.0F);
    }
    for (std::size_t i = 0; i < g.positions.size(); ++i) {
        // Top of the quad (+Y) is v = 0, left (-X) is u = 0, and the bitangent is image-up.
        CHECK(g.attributes[i].uv[0] == (position(g, i).x > 0.0F ? 1.0F : 0.0F));
        CHECK(g.attributes[i].uv[1] == (position(g, i).y > 0.0F ? 0.0F : 1.0F));
        const Vec3 b = bitangent(g, i);
        CHECK(b.x == Approx(0.0F).margin(1e-6F));
        CHECK(b.y == Approx(1.0F));
        CHECK(b.z == Approx(0.0F).margin(1e-6F));
    }
}

TEST_CASE("preview ids are distinct, non-null and differ from the other built-ins",
          "[editor][preview]") {
    using namespace aurore::editor;

    const auto sphere = builtin_preview_sphere_id();
    const auto quad = builtin_preview_quad_id();

    CHECK_FALSE(sphere.is_null());
    CHECK_FALSE(quad.is_null());
    CHECK(sphere != quad);
    for (const auto& other :
         {builtin_cube_id(), builtin_point_marker_id(), builtin_directional_marker_id()}) {
        CHECK(sphere != other);
        CHECK(quad != other);
    }
}
