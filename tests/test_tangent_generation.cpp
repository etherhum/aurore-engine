#include <aurore/assets/tangent_generation.hpp>

#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <limits>
#include <vector>

using aurore::assets::generate_tangents;
using aurore::assets::is_usable_supplied_tangent;
using aurore::assets::Tangent;
using aurore::assets::TangentMesh;
using Catch::Approx;

namespace {

using Positions = std::vector<std::array<float, 3>>;
using Normals = std::vector<std::array<float, 3>>;
using Uvs = std::vector<std::array<float, 2>>;
using Indices = std::vector<std::uint32_t>;

// The unit quad in the XY plane facing +Z. glTF texture coordinates have v pointing down, so
// u = x and v = 1 - y: the image's "up" is +Y and the expected tangent is +X with w = +1.
struct Quad {
    Positions positions{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
    Normals normals{{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
    Uvs uvs{{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    Indices indices{0, 1, 2, 0, 2, 3};
};

void check_tangent(const Tangent& tangent, float x, float y, float z, float w) {
    CHECK(tangent[0] == Approx(x).margin(1e-5));
    CHECK(tangent[1] == Approx(y).margin(1e-5));
    CHECK(tangent[2] == Approx(z).margin(1e-5));
    CHECK(tangent[3] == w);
}

// The tangent of the output vertex a corner refers to.
const Tangent& tangent_of_corner(const TangentMesh& mesh, std::size_t corner) {
    return mesh.tangents[mesh.indices[corner]];
}

} // namespace

TEST_CASE("a quad with plain UVs gets +X tangents with handedness +1 and keeps its vertices",
          "[assets][tangent]") {
    const Quad quad;

    const TangentMesh mesh =
        generate_tangents(quad.positions, quad.normals, quad.uvs, quad.indices);

    // Identical corner tangents keep every vertex shared: counts and order are unchanged.
    REQUIRE(mesh.source.size() == 4);
    REQUIRE(mesh.tangents.size() == 4);
    CHECK(mesh.indices == quad.indices);
    for (std::uint32_t i = 0; i < 4; ++i) {
        CHECK(mesh.source[i] == i);
        check_tangent(mesh.tangents[i], 1, 0, 0, 1);
        // Orthogonal to the normal.
        CHECK(mesh.tangents[i][2] == Approx(0.0F).margin(1e-6));
    }
}

TEST_CASE("a mirrored UV island gets the opposite tangent and handedness", "[assets][tangent]") {
    // Two separate quads (no shared vertices). The second runs u backwards along +X, which also
    // reverses the handedness: dP/du = -X and glTF's bitangent (+Y) = cross(+Z, -X) * w gives -1.
    Quad quad;
    Positions positions = quad.positions;
    Normals normals = quad.normals;
    Uvs uvs = quad.uvs;
    Indices indices = quad.indices;
    for (std::size_t i = 0; i < 4; ++i) {
        positions.push_back({quad.positions[i][0] + 2.0F, quad.positions[i][1], 0.0F});
        normals.push_back({0, 0, 1});
        uvs.push_back({1.0F - quad.uvs[i][0], quad.uvs[i][1]});
    }
    for (std::size_t i = 0; i < 6; ++i) {
        indices.push_back(quad.indices[i] + 4);
    }

    const TangentMesh mesh = generate_tangents(positions, normals, uvs, indices);

    REQUIRE(mesh.source.size() == 8);
    for (std::size_t corner = 0; corner < 6; ++corner) {
        check_tangent(tangent_of_corner(mesh, corner), 1, 0, 0, 1);
    }
    for (std::size_t corner = 6; corner < 12; ++corner) {
        check_tangent(tangent_of_corner(mesh, corner), -1, 0, 0, -1);
    }
}

TEST_CASE("a vertex shared by faces that disagree is split, not given one wrong tangent",
          "[assets][tangent]") {
    // Triangles (0,1,2) and (0,2,3) share vertices 0 and 2. Vertex 3 carries uv (1,1), so the
    // second triangle maps u = y and v = 1 - x: dP/du = +Y, and the reversed orientation makes
    // the handedness -1 (glTF's bitangent +X = cross(+Z, +Y) * -1).
    Quad quad;
    quad.uvs[3] = {1, 1};

    const TangentMesh mesh =
        generate_tangents(quad.positions, quad.normals, quad.uvs, quad.indices);

    // Vertices 0 and 2 are used with two different tangents: one duplicate each, appended after
    // the four input vertices; the index count is unchanged.
    REQUIRE(mesh.source.size() == 6);
    REQUIRE(mesh.indices.size() == 6);
    for (std::uint32_t i = 0; i < 4; ++i) {
        CHECK(mesh.source[i] == i);
    }
    CHECK(mesh.source[4] + mesh.source[5] == 2); // the duplicates copy vertices 0 and 2
    for (std::size_t corner = 0; corner < 3; ++corner) {
        check_tangent(tangent_of_corner(mesh, corner), 1, 0, 0, 1);
        CHECK(mesh.source[mesh.indices[corner]] == quad.indices[corner]);
    }
    for (std::size_t corner = 3; corner < 6; ++corner) {
        check_tangent(tangent_of_corner(mesh, corner), 0, 1, 0, -1);
        CHECK(mesh.source[mesh.indices[corner]] == quad.indices[corner]);
    }
}

TEST_CASE("a tangent is orthogonal to the normal on a tilted, non-axis-aligned triangle fan",
          "[assets][tangent]") {
    // A fan around the origin on a plane tilted 30 degrees about X, with smooth shared normals.
    const float angle = 0.5235988F;
    const glm::vec3 normal(0.0F, -std::sin(angle), std::cos(angle));
    const glm::vec3 axis_u(1.0F, 0.0F, 0.0F);
    const glm::vec3 axis_v(0.0F, std::cos(angle), std::sin(angle)); // in-plane, +v up the slope
    Positions positions{{0, 0, 0}};
    Normals normals{{normal.x, normal.y, normal.z}};
    Uvs uvs{{0.5F, 0.5F}};
    Indices indices;
    constexpr int kRim = 6;
    for (int i = 0; i < kRim; ++i) {
        const float a = static_cast<float>(i) * 6.2831853F / static_cast<float>(kRim);
        const glm::vec3 p = (std::cos(a) * axis_u) + (std::sin(a) * axis_v);
        positions.push_back({p.x, p.y, p.z});
        normals.push_back({normal.x, normal.y, normal.z});
        uvs.push_back({0.5F + (0.5F * std::cos(a)), 0.5F - (0.5F * std::sin(a))});
    }
    for (std::uint32_t i = 0; i < kRim; ++i) {
        indices.insert(indices.end(),
                       {0U, 1U + i, 1U + ((i + 1U) % static_cast<std::uint32_t>(kRim))});
    }

    const TangentMesh mesh = generate_tangents(positions, normals, uvs, indices);

    REQUIRE(mesh.source.size() == positions.size()); // consistent UVs: nothing splits
    for (const Tangent& tangent : mesh.tangents) {
        const glm::vec3 t(tangent[0], tangent[1], tangent[2]);
        CHECK(glm::length(t) == Approx(1.0F).margin(1e-4));
        CHECK(glm::dot(t, normal) == Approx(0.0F).margin(1e-4));
        // dP/du is the u axis, and v points down the slope while the image's up is +v_axis.
        CHECK(t.x == Approx(1.0F).margin(1e-4));
        CHECK(tangent[3] == 1.0F);
    }
}

TEST_CASE("an isolated triangle with no UV area gets no tangent, not MikkTSpace's initial one",
          "[assets][tangent]") {
    // A triangle facing +X with one constant UV: MikkTSpace cannot derive a basis and leaves its
    // initial tspace (1,0,0) / sign -1, which here is even parallel to the normal.
    const Positions positions{{0, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const Normals normals{{1, 0, 0}, {1, 0, 0}, {1, 0, 0}};
    const Uvs uvs{{0.25F, 0.25F}, {0.25F, 0.25F}, {0.25F, 0.25F}};
    const Indices indices{0, 1, 2};

    const TangentMesh mesh = generate_tangents(positions, normals, uvs, indices);

    REQUIRE(mesh.tangents.size() == 3);
    CHECK(mesh.indices == indices);
    for (const Tangent& tangent : mesh.tangents) {
        check_tangent(tangent, 0, 0, 0, 0);
    }
}

TEST_CASE("a zero-area triangle and a NaN triangle get no tangent", "[assets][tangent]") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const Positions positions{{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {nan, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    const Normals normals{{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
    const Uvs uvs{{0, 0}, {1, 0}, {0, 1}, {0, 0}, {1, 0}, {0, 1}};
    const Indices indices{0, 1, 2, 3, 4, 5};

    const TangentMesh mesh = generate_tangents(positions, normals, uvs, indices);

    REQUIRE(mesh.indices.size() == 6);
    for (const Tangent& tangent : mesh.tangents) {
        for (const float component : tangent) {
            CHECK(std::isfinite(component));
        }
        check_tangent(tangent, 0, 0, 0, 0);
    }
}

TEST_CASE("a no-UV-area triangle borrows its neighbour's tangent only at shared vertices",
          "[assets][tangent]") {
    // Triangle (0,2,3) has equal UVs at vertices 2 and 3 (zero UV area) but shares the edge 0-2
    // with the good triangle (0,1,2): MikkTSpace groups its corners at the shared vertices with
    // the neighbour (no split), while vertex 3, which only the degenerate triangle uses, has no
    // basis to derive and gets none.
    Quad quad;
    quad.uvs[3] = quad.uvs[2];

    const TangentMesh mesh =
        generate_tangents(quad.positions, quad.normals, quad.uvs, quad.indices);

    REQUIRE(mesh.source.size() == 4);
    CHECK(mesh.indices == quad.indices);
    for (std::size_t vertex = 0; vertex < 3; ++vertex) {
        check_tangent(mesh.tangents[vertex], 1, 0, 0, 1);
    }
    check_tangent(mesh.tangents[3], 0, 0, 0, 0);
}

TEST_CASE("a corner repeated by a later face reuses the duplicate already made for its tangent",
          "[assets][tangent]") {
    // The split quad of the test above (vertices 0 and 2 get a duplicate for triangle (0,2,3))
    // plus a second copy of that triangle: its corners must reuse the duplicates, not add more.
    Quad quad;
    quad.uvs[3] = {1, 1};
    Indices indices = quad.indices;
    indices.insert(indices.end(), {0, 2, 3});

    const TangentMesh mesh = generate_tangents(quad.positions, quad.normals, quad.uvs, indices);

    CHECK(mesh.source.size() == 6);
    REQUIRE(mesh.indices.size() == 9);
    for (std::size_t corner = 0; corner < 3; ++corner) {
        CHECK(mesh.indices[6 + corner] == mesh.indices[3 + corner]);
    }
}

TEST_CASE("a vertex no face references keeps its slot with no tangent", "[assets][tangent]") {
    Quad quad;
    quad.positions.push_back({5, 5, 5});
    quad.normals.push_back({0, 0, 1});
    quad.uvs.push_back({0.5F, 0.5F});

    const TangentMesh mesh =
        generate_tangents(quad.positions, quad.normals, quad.uvs, quad.indices);

    REQUIRE(mesh.source.size() == 5);
    CHECK(mesh.source[4] == 4);
    check_tangent(mesh.tangents[4], 0, 0, 0, 0);
    check_tangent(mesh.tangents[0], 1, 0, 0, 1);
}

TEST_CASE("only a finite, non-degenerate tangent with w exactly +-1 is usable as supplied",
          "[assets][tangent]") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    CHECK(is_usable_supplied_tangent({1, 0, 0, 1}));
    CHECK(is_usable_supplied_tangent({0, 1, 0, -1}));
    CHECK(is_usable_supplied_tangent({0.6F, 0.8F, 0.0F, 1.0F}));
    CHECK_FALSE(is_usable_supplied_tangent({1, 0, 0, 0.5F}));
    CHECK_FALSE(is_usable_supplied_tangent({1, 0, 0, 0}));
    CHECK_FALSE(is_usable_supplied_tangent({1, 0, 0, 2}));
    CHECK_FALSE(is_usable_supplied_tangent({nan, 0, 0, 1}));
    CHECK_FALSE(is_usable_supplied_tangent({inf, 0, 0, 1}));
    CHECK_FALSE(is_usable_supplied_tangent({1, 0, 0, nan}));
    CHECK_FALSE(is_usable_supplied_tangent({0, 0, 0, 1}));
}

TEST_CASE("the tangent basis of a mirrored model stays right-handed to the mirrored surface",
          "[assets][tangent][mirror]") {
    // The instanced vertex shader transforms the basis like this: the tangent by the model's upper
    // 3x3, the normal by the cofactor matrix times sign(det), and w times sign(det). For any model
    // matrix the bitangent cross(N', T') * w' must equal the transformed surface bitangent
    // M * (cross(N, T) * w) - including a negative determinant, where the plain formula flips.
    const glm::vec3 normal(0, 0, 1);
    const glm::vec3 tangent(1, 0, 0);
    const float w = 1.0F;
    const glm::vec3 bitangent = glm::cross(normal, tangent) * w;

    const std::vector<glm::mat3> models = {
        glm::mat3(1.0F),
        glm::mat3(glm::vec3(-1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)), // mirror X
        glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, -2, 0), glm::vec3(0, 0, 3)), // mirror Y, scale
        glm::mat3(glm::vec3(0.3F, 0.9F, 0.1F), glm::vec3(-0.8F, 0.2F, 0.5F),
                  glm::vec3(0.5F, -0.3F, -1.2F)), // a skewed matrix with a negative determinant
        glm::mat3(glm::vec3(0.0F, 2.0F, 0.0F), glm::vec3(-1.5F, 0, 0), glm::vec3(0, 0, 1)),
    };
    for (const glm::mat3& model : models) {
        const float det = glm::determinant(model);
        REQUIRE(std::abs(det) > 1e-3F);
        const float sign = det < 0.0F ? -1.0F : 1.0F;
        // The shader's cofactor columns: cross products of the matrix columns.
        const glm::mat3 cofactor(glm::cross(model[1], model[2]), glm::cross(model[2], model[0]),
                                 glm::cross(model[0], model[1]));
        const glm::vec3 world_normal = glm::normalize(cofactor * normal * sign);
        const glm::vec3 world_tangent = glm::normalize(model * tangent);
        const float world_w = w * sign;

        const glm::vec3 shaded = glm::cross(world_normal, world_tangent) * world_w;
        const glm::vec3 geometric = model * bitangent;
        // The shaded bitangent lies on the correct side of the transformed surface bitangent: for
        // any matrix, cross(N', M*T) . (M*B) = w * det * |N'|^2, which w * sign(det) makes
        // positive. A plain (uncorrected) w gives a negative dot for every mirrored model.
        CHECK(glm::dot(shaded, geometric) > 0.0F);
        // Models whose columns stay orthogonal (rotations, mirrors, axis scales) keep the exact
        // direction as well; a skewed matrix only keeps the side.
        if (std::abs(glm::dot(model[0], model[1])) + std::abs(glm::dot(model[1], model[2])) +
                std::abs(glm::dot(model[0], model[2])) <
            1e-4F) {
            CHECK(glm::dot(glm::normalize(shaded), glm::normalize(geometric)) ==
                  Approx(1.0F).margin(1e-4));
        }
    }
}
