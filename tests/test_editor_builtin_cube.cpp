#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <glm/glm.hpp>
#include <set>

#include "../editor/builtin_cube.hpp"

using aurore::editor::builtin_cube_geometry;
using aurore::editor::kBuiltinCubeHalfExtent;
using aurore::editor::kBuiltinCubeIndexCount;
using aurore::editor::kBuiltinCubeVertexCount;
using Catch::Approx;

namespace {

glm::vec3 position(std::uint32_t index) {
    const auto& p = builtin_cube_geometry().positions[index].pos;
    return {p[0], p[1], p[2]};
}
glm::vec3 normal(std::uint32_t index) {
    const auto& n = builtin_cube_geometry().attributes[index].normal;
    return {n[0], n[1], n[2]};
}

} // namespace

TEST_CASE("the built-in cube keeps the +-0.5 extents of its fixed asset id", "[editor][cube]") {
    glm::vec3 lo{1e9F};
    glm::vec3 hi{-1e9F};
    for (std::uint32_t i = 0; i < kBuiltinCubeVertexCount; ++i) {
        lo = glm::min(lo, position(i));
        hi = glm::max(hi, position(i));
    }
    for (int axis = 0; axis < 3; ++axis) {
        CHECK(lo[axis] == Approx(-kBuiltinCubeHalfExtent));
        CHECK(hi[axis] == Approx(kBuiltinCubeHalfExtent));
    }
}

TEST_CASE("every built-in cube triangle winds counter-clockwise seen from outside",
          "[editor][cube]") {
    const auto& cube = builtin_cube_geometry();
    REQUIRE(cube.indices.size() % 3 == 0);
    for (std::size_t t = 0; t < cube.indices.size(); t += 3) {
        const std::uint32_t a = cube.indices[t];
        const std::uint32_t b = cube.indices[t + 1];
        const std::uint32_t c = cube.indices[t + 2];
        REQUIRE(a < kBuiltinCubeVertexCount);
        REQUIRE(b < kBuiltinCubeVertexCount);
        REQUIRE(c < kBuiltinCubeVertexCount);

        const glm::vec3 geometric =
            glm::cross(position(b) - position(a), position(c) - position(a));
        // The stored normal is outward (the vertex is on the face it names) and agrees with the
        // winding: a counter-clockwise triangle's right-handed normal points outward.
        CHECK(glm::dot(geometric, normal(a)) > 0.0F);
        CHECK(glm::dot(position(a), normal(a)) == Approx(kBuiltinCubeHalfExtent));
        CHECK(normal(a) == normal(b));
        CHECK(normal(a) == normal(c));
    }
}

TEST_CASE("the built-in cube has six unit axis-aligned faces of four vertices each",
          "[editor][cube]") {
    std::set<std::array<float, 3>> distinct_normals;
    for (std::uint32_t i = 0; i < kBuiltinCubeVertexCount; ++i) {
        const glm::vec3 n = normal(i);
        CHECK(glm::length(n) == Approx(1.0F));
        distinct_normals.insert({n.x, n.y, n.z});
    }
    CHECK(distinct_normals.size() == 6);
    CHECK(builtin_cube_geometry().indices.size() == kBuiltinCubeIndexCount);

    // Two triangles per face cover the face's unit square: total surface area 6.
    float area = 0.0F;
    const auto& cube = builtin_cube_geometry();
    for (std::size_t t = 0; t < cube.indices.size(); t += 3) {
        const glm::vec3 a = position(cube.indices[t]);
        area += 0.5F * glm::length(glm::cross(position(cube.indices[t + 1]) - a,
                                              position(cube.indices[t + 2]) - a));
    }
    CHECK(area == Approx(6.0F));
}
