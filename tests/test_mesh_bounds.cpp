#include <aurore/assets/gltf_mesh_importer.hpp>
#include <aurore/assets/mesh_asset.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "null_device.hpp"

using aurore::assets::import_gltf_mesh;
using aurore::test::NullDevice;

namespace {

std::string base64(const std::vector<std::uint8_t>& bytes) {
    constexpr std::string_view kAlphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const std::uint32_t b0 = bytes[i];
        const std::uint32_t b1 = i + 1 < bytes.size() ? bytes[i + 1] : 0U;
        const std::uint32_t b2 = i + 2 < bytes.size() ? bytes[i + 2] : 0U;
        const std::uint32_t triple = (b0 << 16U) | (b1 << 8U) | b2;
        out += kAlphabet[(triple >> 18U) & 63U];
        out += kAlphabet[(triple >> 12U) & 63U];
        out += i + 1 < bytes.size() ? kAlphabet[(triple >> 6U) & 63U] : '=';
        out += i + 2 < bytes.size() ? kAlphabet[triple & 63U] : '=';
    }
    return out;
}

// A one-primitive glTF whose single buffer (embedded as a data URI) holds the given
// positions followed by six uint16 indices: the test owns the vertex data, so the
// expected bounds are computed here, not read back from the importer.
struct ScopedGltf {
    std::filesystem::path path;

    ScopedGltf(const std::string& name, const std::vector<std::array<float, 3>>& positions) {
        std::vector<std::uint8_t> bytes(positions.size() * 12U + 12U);
        std::memcpy(bytes.data(), positions.data(), positions.size() * 12U);
        const std::array<std::uint16_t, 6> indices{0, 1, 2, 2, 1, 3};
        std::memcpy(bytes.data() + positions.size() * 12U, indices.data(), sizeof(indices));

        const std::string json =
            R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":)" +
            std::to_string(bytes.size()) + R"(,"uri":"data:application/octet-stream;base64,)" +
            base64(bytes) + R"("}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":)" +
            std::to_string(positions.size() * 12U) + R"(},{"buffer":0,"byteOffset":)" +
            std::to_string(positions.size() * 12U) +
            R"(,"byteLength":12}],"accessors":[{"bufferView":0,"componentType":5126,"count":)" +
            std::to_string(positions.size()) +
            R"(,"type":"VEC3"},{"bufferView":1,"componentType":5123,"count":6,"type":"SCALAR"}],)"
            R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}]})";

        path = std::filesystem::temp_directory_path() / ("aurore_mesh_bounds_" + name + ".gltf");
        std::ofstream file(path, std::ios::binary);
        file << json;
    }
    ~ScopedGltf() {
        std::filesystem::remove(path);
    }
    ScopedGltf(const ScopedGltf&) = delete;
    ScopedGltf& operator=(const ScopedGltf&) = delete;
};

} // namespace

TEST_CASE("import_gltf_mesh records the local min/max of the vertex positions",
          "[assets][bounds]") {
    const std::vector<std::array<float, 3>> positions{
        {-1.0F, -2.0F, -3.0F}, {4.0F, -2.0F, 0.5F}, {0.0F, 5.0F, -3.0F}, {2.0F, 1.0F, 7.0F}};
    ScopedGltf gltf("known", positions);
    NullDevice device;

    const auto mesh = import_gltf_mesh(gltf.path, device).mesh;

    REQUIRE(mesh.bounds.valid);
    CHECK(mesh.bounds.min == aurore::core::Vec3{-1.0F, -2.0F, -3.0F});
    CHECK(mesh.bounds.max == aurore::core::Vec3{4.0F, 5.0F, 7.0F});
    CHECK(mesh.index_count == 6);
}

TEST_CASE("import_gltf_mesh bounds are not valid when a position is non-finite",
          "[assets][bounds]") {
    const float inf = std::numeric_limits<float>::infinity();
    ScopedGltf gltf(
        "nonfinite",
        {{0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {inf, 1.0F, 0.0F}, {0.0F, 1.0F, 1.0F}});
    NullDevice device;

    const auto mesh = import_gltf_mesh(gltf.path, device).mesh;

    CHECK_FALSE(mesh.bounds.valid);
    CHECK(mesh.index_count == 6); // the mesh itself still imports
}
