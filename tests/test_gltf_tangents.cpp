#include <aurore/assets/gltf_mesh_importer.hpp>
#include <aurore/assets/mesh_asset.hpp>

#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::import_gltf_mesh;
using aurore::assets::ImportedModel;
using aurore::assets::ImportError;
using aurore::assets::ImportErrorKind;
using aurore::assets::MeshAttributeVertex;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using aurore::test::write_text_file;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace {

using Vec3 = std::array<float, 3>;
using Vec2 = std::array<float, 2>;
using Vec4 = std::array<float, 4>;

std::string base64(const std::vector<std::uint8_t>& bytes) {
    static constexpr char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string text;
    text.reserve(((bytes.size() + 2) / 3) * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const std::uint32_t b0 = bytes[i];
        const std::uint32_t b1 = i + 1 < bytes.size() ? bytes[i + 1] : 0U;
        const std::uint32_t b2 = i + 2 < bytes.size() ? bytes[i + 2] : 0U;
        const std::uint32_t triple = (b0 << 16U) | (b1 << 8U) | b2;
        text.push_back(kAlphabet[(triple >> 18U) & 63U]);
        text.push_back(kAlphabet[(triple >> 12U) & 63U]);
        text.push_back(i + 1 < bytes.size() ? kAlphabet[(triple >> 6U) & 63U] : '=');
        text.push_back(i + 2 < bytes.size() ? kAlphabet[triple & 63U] : '=');
    }
    return text;
}

template <typename T>
void append_bytes(std::vector<std::uint8_t>& buffer, const std::vector<T>& values) {
    const std::size_t at = buffer.size();
    buffer.resize(at + (values.size() * sizeof(T)));
    std::memcpy(buffer.data() + at, values.data(), values.size() * sizeof(T));
}

// One primitive of a self-contained glTF: every attribute is optional like in the format.
struct Prim {
    std::vector<Vec3> positions;
    std::optional<std::vector<Vec3>> normals;
    std::optional<std::vector<Vec2>> uvs;
    std::optional<std::vector<Vec4>> tangents;
    std::optional<std::vector<Vec3>> tangents_as_vec3; // a malformed TANGENT accessor
    std::vector<std::uint32_t> indices;
};

// Writes `<dir>/model.gltf` (one node, one mesh, one primitive, an embedded base64 buffer).
std::filesystem::path write_gltf(const TempDir& dir, const Prim& prim) {
    std::vector<std::uint8_t> buffer;
    std::string views;
    std::string accessors;
    std::string attributes;
    const auto add = [&](const char* semantic, const char* type, std::size_t count,
                         std::size_t byte_offset, std::size_t byte_length) {
        const std::size_t view = views.empty() ? 0 : std::count(views.begin(), views.end(), '{');
        views += std::string(views.empty() ? "" : ",") +
                 "{\"buffer\":0,\"byteOffset\":" + std::to_string(byte_offset) +
                 ",\"byteLength\":" + std::to_string(byte_length) + "}";
        accessors += std::string(accessors.empty() ? "" : ",") +
                     "{\"bufferView\":" + std::to_string(view) +
                     ",\"componentType\":5126,\"count\":" + std::to_string(count) + ",\"type\":\"" +
                     type + "\"}";
        attributes += std::string(attributes.empty() ? "" : ",") + "\"" + semantic +
                      "\":" + std::to_string(view);
    };
    std::size_t offset = 0;
    const auto push = [&](const char* semantic, const char* type, auto const& values) {
        append_bytes(buffer, values);
        add(semantic, type, values.size(), offset, buffer.size() - offset);
        offset = buffer.size();
    };
    push("POSITION", "VEC3", prim.positions);
    if (prim.normals) {
        push("NORMAL", "VEC3", *prim.normals);
    }
    if (prim.uvs) {
        push("TEXCOORD_0", "VEC2", *prim.uvs);
    }
    if (prim.tangents) {
        push("TANGENT", "VEC4", *prim.tangents);
    }
    if (prim.tangents_as_vec3) {
        push("TANGENT", "VEC3", *prim.tangents_as_vec3);
    }
    // The indices go last as their own view and an unsigned-int accessor.
    append_bytes(buffer, prim.indices);
    const std::size_t index_view = std::count(views.begin(), views.end(), '{');
    views += ",{\"buffer\":0,\"byteOffset\":" + std::to_string(offset) +
             ",\"byteLength\":" + std::to_string(buffer.size() - offset) + "}";
    accessors += ",{\"bufferView\":" + std::to_string(index_view) +
                 ",\"componentType\":5125,\"count\":" + std::to_string(prim.indices.size()) +
                 ",\"type\":\"SCALAR\"}";
    const std::size_t index_accessor = std::count(accessors.begin(), accessors.end(), '{') - 1;

    const std::string json =
        "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
        "\"nodes\":[{\"mesh\":0}],\"meshes\":[{\"primitives\":[{\"attributes\":{" +
        attributes + "},\"indices\":" + std::to_string(index_accessor) +
        "}]}],\"buffers\":[{\"byteLength\":" + std::to_string(buffer.size()) +
        ",\"uri\":\"data:application/octet-stream;base64," + base64(buffer) +
        "\"}],\"bufferViews\":[" + views + "],\"accessors\":[" + accessors + "]}";
    const std::filesystem::path path = dir.root / "model.gltf";
    write_text_file(path, json);
    return path;
}

// The unit quad in the XY plane facing +Z with glTF UVs (u = x, v = 1 - y): tangent +X, w = +1.
Prim quad() {
    return Prim{.positions = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}},
                .normals = std::vector<Vec3>{{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}},
                .uvs = std::vector<Vec2>{{0, 1}, {1, 1}, {1, 0}, {0, 0}},
                .tangents = std::nullopt,
                .tangents_as_vec3 = std::nullopt,
                .indices = {0, 1, 2, 0, 2, 3}};
}

struct Imported {
    CountingDevice device;
    ImportedModel model;
    std::vector<MeshAttributeVertex> attributes() const {
        return device.read_as<MeshAttributeVertex>(model.mesh.attribute_buffer);
    }
    std::vector<std::uint32_t> indices() const {
        return device.read_as<std::uint32_t>(model.mesh.index_buffer);
    }
};

Imported import_prim(const Prim& prim) {
    const TempDir dir("aurore_gltf_tangent_");
    Imported imported;
    imported.model = import_gltf_mesh(write_gltf(dir, prim), imported.device);
    return imported;
}

void check_tangent(const MeshAttributeVertex& vertex, float x, float y, float z, float w) {
    CHECK(vertex.tangent[0] == Approx(x).margin(1e-5));
    CHECK(vertex.tangent[1] == Approx(y).margin(1e-5));
    CHECK(vertex.tangent[2] == Approx(z).margin(1e-5));
    CHECK(vertex.tangent[3] == w);
}

bool mentions_tangent(const ImportedModel& model) {
    for (const std::string& warning : model.warnings) {
        if (warning.find("TANGENT") != std::string::npos) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("a primitive with normals and UVs but no TANGENT gets generated tangents",
          "[assets][import][tangent]") {
    const Imported imported = import_prim(quad());

    const auto attributes = imported.attributes();
    REQUIRE(attributes.size() == 4); // consistent UVs: shared vertices stay shared
    CHECK(imported.indices() == std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3});
    for (const MeshAttributeVertex& vertex : attributes) {
        check_tangent(vertex, 1, 0, 0, 1);
        CHECK(vertex.tangent[0] * vertex.normal[0] + vertex.tangent[1] * vertex.normal[1] +
                  vertex.tangent[2] * vertex.normal[2] ==
              Approx(0.0F).margin(1e-6));
    }
    CHECK_FALSE(mentions_tangent(imported.model));
}

TEST_CASE("a usable supplied TANGENT is kept as is, even against the generated one",
          "[assets][import][tangent]") {
    Prim prim = quad();
    // Deliberately not what MikkTSpace would generate (+X, +1): the file's tangents win.
    prim.tangents = std::vector<Vec4>(4, Vec4{0, 1, 0, -1});

    const Imported imported = import_prim(prim);

    const auto attributes = imported.attributes();
    REQUIRE(attributes.size() == 4);
    for (const MeshAttributeVertex& vertex : attributes) {
        check_tangent(vertex, 0, 1, 0, -1);
    }
    CHECK_FALSE(mentions_tangent(imported.model));
}

TEST_CASE("an unusable supplied TANGENT is replaced by a generated one and reported",
          "[assets][import][tangent]") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<Vec4> bad_values = {
        {0, 1, 0, 0.5F}, // handedness not +-1
        {nan, 0, 0, 1},  // non-finite
        {0, 0, 0, 1},    // no direction
    };
    for (const Vec4& bad : bad_values) {
        Prim prim = quad();
        std::vector<Vec4> tangents(4, Vec4{0, 1, 0, -1});
        tangents[2] = bad; // one bad element condemns the primitive's supplied tangents
        prim.tangents = tangents;

        const Imported imported = import_prim(prim);

        const auto attributes = imported.attributes();
        REQUIRE(attributes.size() == 4);
        for (const MeshAttributeVertex& vertex : attributes) {
            check_tangent(vertex, 1, 0, 0, 1); // the generated basis, not the file's
        }
        CHECK(mentions_tangent(imported.model));
    }
}

TEST_CASE("a primitive without UVs has zero tangents and keeps its vertices",
          "[assets][import][tangent]") {
    Prim prim = quad();
    prim.uvs = std::nullopt;

    const Imported imported = import_prim(prim);

    const auto attributes = imported.attributes();
    REQUIRE(attributes.size() == 4);
    CHECK(imported.indices() == std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3});
    for (const MeshAttributeVertex& vertex : attributes) {
        check_tangent(vertex, 0, 0, 0, 0);
    }
}

TEST_CASE("a de-indexed flat-normal primitive gets tangents orthogonal to its face normals",
          "[assets][import][tangent]") {
    Prim prim = quad();
    prim.normals = std::nullopt; // glTF: flat normals, one vertex per triangle corner

    const Imported imported = import_prim(prim);

    const auto attributes = imported.attributes();
    REQUIRE(attributes.size() == 6); // two triangles, de-indexed
    CHECK(imported.indices() == std::vector<std::uint32_t>{0, 1, 2, 3, 4, 5});
    for (const MeshAttributeVertex& vertex : attributes) {
        CHECK(vertex.normal[2] == Approx(1.0F));
        check_tangent(vertex, 1, 0, 0, 1);
    }
}

TEST_CASE("a vertex whose faces disagree on the tangent is split on import",
          "[assets][import][tangent]") {
    Prim prim = quad();
    (*prim.uvs)[3] = {1, 1}; // the second triangle's UV orientation is reversed

    const Imported imported = import_prim(prim);

    const auto attributes = imported.attributes();
    const auto indices = imported.indices();
    REQUIRE(indices.size() == 6);
    CHECK(attributes.size() == 6); // vertices 0 and 2 each gained a duplicate
    CHECK(imported.model.mesh.index_count == 6);
    for (std::size_t corner = 0; corner < 3; ++corner) {
        check_tangent(attributes[indices[corner]], 1, 0, 0, 1);
    }
    for (std::size_t corner = 3; corner < 6; ++corner) {
        check_tangent(attributes[indices[corner]], 0, 1, 0, -1);
    }
    // Every duplicate keeps its source vertex's position stream entry.
    const auto positions = imported.device.read_as<Vec3>(imported.model.mesh.vertex_buffer);
    REQUIRE(positions.size() == attributes.size());
    CHECK(positions[indices[0]] == Vec3{0, 0, 0});
    CHECK(positions[indices[3]] == Vec3{0, 0, 0});
    CHECK(positions[indices[4]] == Vec3{1, 1, 0});
}

TEST_CASE("a malformed TANGENT accessor refuses the file like a malformed NORMAL",
          "[assets][import][tangent][reject]") {
    SECTION("a VEC3 TANGENT") {
        Prim prim = quad();
        prim.tangents_as_vec3 = std::vector<Vec3>(4, Vec3{1, 0, 0});
        const TempDir dir("aurore_gltf_tangent_");
        CountingDevice device;
        try {
            (void)import_gltf_mesh(write_gltf(dir, prim), device);
            FAIL("expected an ImportError");
        } catch (const ImportError& error) {
            CHECK(error.kind() == ImportErrorKind::InvalidAttribute);
            CHECK_THAT(error.what(), ContainsSubstring("TANGENT"));
        }
        CHECK(device.buffers_created() == 0);
    }
    SECTION("a TANGENT with the wrong element count") {
        Prim prim = quad();
        prim.tangents = std::vector<Vec4>(3, Vec4{1, 0, 0, 1});
        const TempDir dir("aurore_gltf_tangent_");
        CountingDevice device;
        try {
            (void)import_gltf_mesh(write_gltf(dir, prim), device);
            FAIL("expected an ImportError");
        } catch (const ImportError& error) {
            CHECK(error.kind() == ImportErrorKind::InvalidAttribute);
            CHECK_THAT(error.what(), ContainsSubstring("TANGENT has 3 elements"));
        }
        CHECK(device.buffers_created() == 0);
    }
}

TEST_CASE("the committed NormalTangentTest model (no TANGENT) imports with a full basis",
          "[assets][import][tangent][content]") {
    CountingDevice device;
    const std::filesystem::path model = std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) /
                                        "Assets" / "Models" / "NormalTangentTest" /
                                        "NormalTangentTest.gltf";
    const ImportedModel imported = import_gltf_mesh(model, device);

    const auto attributes = device.read_as<MeshAttributeVertex>(imported.mesh.attribute_buffer);
    REQUIRE_FALSE(attributes.empty());
    for (const MeshAttributeVertex& vertex : attributes) {
        const float length = std::sqrt((vertex.tangent[0] * vertex.tangent[0]) +
                                       (vertex.tangent[1] * vertex.tangent[1]) +
                                       (vertex.tangent[2] * vertex.tangent[2]));
        // A real model without a TANGENT attribute: every vertex has a unit tangent orthogonal to
        // its normal and a handedness of +-1.
        CHECK(length == Approx(1.0F).margin(1e-3));
        CHECK((vertex.tangent[0] * vertex.normal[0]) + (vertex.tangent[1] * vertex.normal[1]) +
                  (vertex.tangent[2] * vertex.normal[2]) ==
              Approx(0.0F).margin(2e-3));
        CHECK(std::abs(vertex.tangent[3]) == 1.0F);
    }
}

TEST_CASE("a supplied TANGENT is ignored without NORMAL, even a malformed one",
          "[assets][import][tangent]") {
    Prim prim = quad();
    prim.normals = std::nullopt;
    prim.tangents_as_vec3 =
        std::vector<Vec3>(4, Vec3{1, 0, 0}); // would refuse the file with NORMAL

    const Imported imported = import_prim(prim);

    const auto attributes = imported.attributes();
    REQUIRE(attributes.size() == 6); // de-indexed flat normals
    for (const MeshAttributeVertex& vertex : attributes) {
        check_tangent(vertex, 1, 0, 0, 1); // generated, not read
    }
    CHECK_FALSE(mentions_tangent(imported.model));
}

TEST_CASE("a usable supplied TANGENT is kept on a primitive without UVs",
          "[assets][import][tangent]") {
    Prim prim = quad();
    prim.uvs = std::nullopt;
    prim.tangents = std::vector<Vec4>(4, Vec4{0, 1, 0, -1});

    const Imported imported = import_prim(prim);

    const auto attributes = imported.attributes();
    REQUIRE(attributes.size() == 4);
    for (const MeshAttributeVertex& vertex : attributes) {
        check_tangent(vertex, 0, 1, 0, -1);
    }
}
