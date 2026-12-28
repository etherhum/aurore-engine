#include <aurore/assets/mesh_data.hpp>
#include <aurore/residency/mesh_asset.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "counting_device.hpp"

using aurore::assets::find_sub_mesh;
using aurore::assets::MeshAsset;
using aurore::assets::MeshAttributeVertex;
using aurore::assets::MeshData;
using aurore::assets::SubMesh;
using aurore::test::CountingDevice;

namespace {

MeshData triangle() {
    MeshData mesh;
    mesh.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    mesh.attributes.resize(3, MeshAttributeVertex{.normal = {0, 0, 1}, .uv = {}, .tangent = {}});
    mesh.indices = {0, 1, 2};
    mesh.bounds = {.min = {0, 0, 0}, .max = {1, 1, 0}, .valid = true};
    mesh.sub_meshes = {SubMesh{.first_index = 0, .index_count = 3, .bounds = mesh.bounds}};
    return mesh;
}

bool has(aurore::rhi::BufferUsage usage, aurore::rhi::BufferUsage bit) {
    return (static_cast<std::uint32_t>(usage) & static_cast<std::uint32_t>(bit)) != 0;
}

} // namespace

TEST_CASE("a mesh uploads in slices into one buffer per stream, each typed for its use",
          "[residency][mesh]") {
    const MeshData mesh = triangle();
    CountingDevice device;

    const MeshAsset asset = aurore::assets::create_mesh_buffers(device, mesh);

    CHECK(device.buffers_created() == 3);
    // In slices that cross the streams' borders, as a frame budget cuts them.
    const std::uint64_t total = aurore::assets::mesh_bytes(mesh);
    for (std::uint64_t at = 0; at < total;) {
        const std::uint64_t copied = aurore::assets::upload_mesh_bytes(device, asset, mesh, at, 40);
        REQUIRE(copied > 0);
        REQUIRE(copied <= 40);
        at += copied;
    }
    CHECK(aurore::assets::upload_mesh_bytes(device, asset, mesh, total, 40) == 0);
    CHECK(device.live_buffers() == 3);
    CHECK(device.read_as<std::array<float, 3>>(asset.vertex_buffer) == mesh.positions);
    CHECK(device.read_as<std::uint32_t>(asset.index_buffer) == mesh.indices);
    CHECK(device.bytes(asset.attribute_buffer).size() == 3 * sizeof(MeshAttributeVertex));
    CHECK(device.read_as<MeshAttributeVertex>(asset.attribute_buffer)[2].normal[2] == 1.0F);
    CHECK(has(device.usage(asset.vertex_buffer), aurore::rhi::BufferUsage::VertexBuffer));
    CHECK(has(device.usage(asset.attribute_buffer), aurore::rhi::BufferUsage::VertexBuffer));
    CHECK(has(device.usage(asset.index_buffer), aurore::rhi::BufferUsage::IndexBuffer));
    CHECK_FALSE(has(device.usage(asset.vertex_buffer), aurore::rhi::BufferUsage::StorageBuffer));
    CHECK(asset.index_count == 3);
    REQUIRE(asset.sub_meshes.size() == 1);
    CHECK(asset.sub_meshes[0].index_count == 3);
    CHECK(asset.bounds.valid);
    CHECK(asset.bounds.max == mesh.bounds.max);
}

TEST_CASE("a skinned mesh has a fourth buffer with its joints and weights", "[residency][mesh]") {
    MeshData mesh = triangle();
    mesh.skin.resize(3, {.joints = {1, 2, 0, 0}, .weights = {0.75F, 0.25F, 0.0F, 0.0F}});
    CountingDevice device;
    const MeshAsset asset = aurore::assets::create_mesh_buffers(device, mesh);
    const std::uint64_t total = aurore::assets::mesh_bytes(mesh);
    CHECK(total == aurore::assets::mesh_bytes(triangle()) + 60);
    for (std::uint64_t at = 0; at < total;) {
        at += aurore::assets::upload_mesh_bytes(device, asset, mesh, at, 40);
    }
    CHECK(device.live_buffers() == 4);
    const auto skin = device.read_as<aurore::assets::MeshSkinVertex>(asset.skin_buffer);
    REQUIRE(skin.size() == 3);
    CHECK(skin[2].joints[1] == 2);
    CHECK(skin[2].weights[0] == 0.75F);
    CHECK(asset.vertex_count == 3);
    // The compute pass that moves it reads every stream but the indices.
    for (const auto buffer : {asset.vertex_buffer, asset.attribute_buffer, asset.skin_buffer}) {
        CHECK(has(device.usage(buffer), aurore::rhi::BufferUsage::StorageBuffer));
    }
    CHECK(has(device.usage(asset.vertex_buffer), aurore::rhi::BufferUsage::VertexBuffer));
    aurore::assets::destroy_mesh_buffers(device, asset);
    CHECK(device.live_buffers() == 0);
}

TEST_CASE("a GPU failure at any creation step destroys every buffer created for the mesh",
          "[residency][mesh][lifetime]") {
    for (std::size_t step = 1; step <= 3; ++step) {
        CAPTURE(step);
        CountingDevice device;
        device.fail_creation_at(step);
        CHECK_THROWS_AS(aurore::assets::create_mesh_buffers(device, triangle()),
                        std::runtime_error);
        CHECK(device.live_buffers() == 0);
    }
}

TEST_CASE("find_sub_mesh selects by exact first_index and never a different range",
          "[residency][submesh]") {
    MeshAsset imported;
    imported.index_count = 9;
    imported.bounds = {.min = {0, 0, 0}, .max = {2, 2, 0}, .valid = true};
    imported.sub_meshes = {
        SubMesh{.first_index = 0,
                .index_count = 3,
                .bounds = {.min = {0, 0, 0}, .max = {1, 1, 0}, .valid = true}},
        SubMesh{.first_index = 3,
                .index_count = 6,
                .bounds = {.min = {0, 0, 0}, .max = {2, 2, 0}, .valid = true}},
    };

    const auto second = find_sub_mesh(imported, 3);
    REQUIRE(second.has_value());
    CHECK(second->first_index == 3);
    CHECK(second->index_count == 6);
    CHECK(second->bounds.max == aurore::core::Vec3{2, 2, 0});
    CHECK(find_sub_mesh(imported, 0)->index_count == 3);
    // Between two ranges, past the end, and an off-by-one are all "not drawn".
    CHECK_FALSE(find_sub_mesh(imported, 1).has_value());
    CHECK_FALSE(find_sub_mesh(imported, 9).has_value());
    CHECK_FALSE(find_sub_mesh(imported, 4).has_value());

    // A procedural/legacy asset (empty table) keeps today's meaning: the whole index_count
    // starting at the entity's first_index (the retired pbr_demo sample's slice pattern).
    MeshAsset legacy;
    legacy.index_count = 36;
    legacy.bounds = {.min = {-0.5F, -0.5F, -0.5F}, .max = {0.5F, 0.5F, 0.5F}, .valid = true};
    const auto slice = find_sub_mesh(legacy, 72);
    REQUIRE(slice.has_value());
    CHECK(slice->first_index == 72);
    CHECK(slice->index_count == 36);
    CHECK(slice->bounds.valid);
}
