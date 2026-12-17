#include <aurore/assets/gltf_mesh_importer.hpp>
#include <aurore/assets/mesh_asset.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::find_sub_mesh;
using aurore::assets::import_gltf_mesh;
using aurore::assets::ImportedModel;
using aurore::assets::ImportError;
using aurore::assets::ImportErrorKind;
using aurore::assets::MeshAsset;
using aurore::assets::MeshAttributeVertex;
using aurore::assets::ModelNode;
using aurore::assets::SubMesh;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace {

using Position = std::array<float, 3>;
using Indices = std::vector<std::uint32_t>;

// The project-authored fixtures live outside any project's Assets/ and are copied into a temp
// directory first: importing writes nothing today, but callers (AssetManager) write sidecars
// beside the source, so the committed files are never used in place.
struct FixtureDir {
    TempDir dir{"aurore_gltf_"};

    std::filesystem::path copy(const std::string& name,
                               std::initializer_list<std::string> extra_files = {}) const {
        const std::filesystem::path source(AURORE_GLTF_FIXTURES_DIR);
        std::filesystem::copy_file(source / name, dir.root / name);
        for (const std::string& extra : extra_files) {
            std::filesystem::copy_file(source / extra, dir.root / extra);
        }
        return dir.root / name;
    }
};

struct Loaded {
    CountingDevice device;
    ImportedModel model;
};

Loaded import_fixture(const std::string& name) {
    const FixtureDir fixtures;
    const std::filesystem::path path =
        fixtures.copy(name, name == "triangle_external.gltf"
                                ? std::initializer_list<std::string>{"triangle_external.bin"}
                                : std::initializer_list<std::string>{});
    Loaded loaded;
    loaded.model = import_gltf_mesh(path, loaded.device);
    return loaded;
}

std::vector<Position> positions_of(const Loaded& loaded) {
    return loaded.device.read_as<Position>(loaded.model.mesh.vertex_buffer);
}
std::vector<MeshAttributeVertex> attributes_of(const Loaded& loaded) {
    return loaded.device.read_as<MeshAttributeVertex>(loaded.model.mesh.attribute_buffer);
}
Indices indices_of(const Loaded& loaded) {
    return loaded.device.read_as<std::uint32_t>(loaded.model.mesh.index_buffer);
}

void check_normal(const MeshAttributeVertex& vertex, float x, float y, float z) {
    CHECK(vertex.normal[0] == Approx(x));
    CHECK(vertex.normal[1] == Approx(y));
    CHECK(vertex.normal[2] == Approx(z));
}

void check_uv(const MeshAttributeVertex& vertex, float u, float v) {
    CHECK(vertex.uv[0] == Approx(u));
    CHECK(vertex.uv[1] == Approx(v));
}

void check_triangle(const Loaded& loaded) {
    const MeshAsset& mesh = loaded.model.mesh;
    CHECK(positions_of(loaded) == std::vector<Position>{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}});
    const auto attributes = attributes_of(loaded);
    REQUIRE(attributes.size() == 3);
    for (const auto& vertex : attributes) {
        check_normal(vertex, 0, 0, 1);
    }
    check_uv(attributes[0], 0, 0);
    check_uv(attributes[1], 1, 0);
    check_uv(attributes[2], 0, 1);
    CHECK(indices_of(loaded) == Indices{0, 1, 2});
    CHECK(mesh.index_count == 3);
    REQUIRE(mesh.sub_meshes.size() == 1);
    CHECK(mesh.sub_meshes[0].first_index == 0);
    CHECK(mesh.sub_meshes[0].index_count == 3);
    REQUIRE(mesh.bounds.valid);
    CHECK(mesh.bounds.min == aurore::core::Vec3{0, 0, 0});
    CHECK(mesh.bounds.max == aurore::core::Vec3{1, 1, 0});
}

} // namespace

TEST_CASE("a self-contained GLB imports positions, normals, UVs, indices and bounds",
          "[assets][import]") {
    const Loaded loaded = import_fixture("triangle.glb");
    check_triangle(loaded);
    REQUIRE(loaded.model.nodes.size() == 1);
    CHECK(loaded.model.nodes[0].name == "Tri");
    CHECK(loaded.model.nodes[0].parent == -1);
    CHECK(loaded.model.nodes[0].sub_meshes == std::vector<std::uint32_t>{0});
    CHECK(loaded.model.warnings.empty());

    // One vertex, one index and one attribute buffer, each uploaded once and typed for its use.
    CHECK(loaded.device.buffers_created() == 3);
    CHECK(loaded.device.uploads() == 3);
    CHECK(loaded.device.live_buffers() == 3);
    CHECK(loaded.device.bytes(loaded.model.mesh.vertex_buffer).size() == 3 * 12);
    CHECK(loaded.device.bytes(loaded.model.mesh.attribute_buffer).size() == 3 * 36);
    CHECK(loaded.device.bytes(loaded.model.mesh.index_buffer).size() == 3 * 4);
    CHECK((static_cast<std::uint32_t>(loaded.device.usage(loaded.model.mesh.vertex_buffer)) &
           static_cast<std::uint32_t>(aurore::rhi::BufferUsage::VertexBuffer)) != 0);
    CHECK((static_cast<std::uint32_t>(loaded.device.usage(loaded.model.mesh.index_buffer)) &
           static_cast<std::uint32_t>(aurore::rhi::BufferUsage::IndexBuffer)) != 0);
}

TEST_CASE("a .gltf with an external .bin imports the same model as the GLB", "[assets][import]") {
    check_triangle(import_fixture("triangle_external.gltf"));
}

TEST_CASE("non-ASCII file and folder names import (lossless native paths)", "[assets][import]") {
    const FixtureDir fixtures;
    const std::filesystem::path folder = fixtures.dir.root / std::filesystem::path(u8"モデル");
    std::filesystem::create_directories(folder);
    const std::filesystem::path source(AURORE_GLTF_FIXTURES_DIR);

    SECTION("a GLB") {
        const std::filesystem::path target = folder / std::filesystem::path(u8"三角形.glb");
        std::filesystem::copy_file(source / "triangle.glb", target);
        Loaded loaded;
        loaded.model = import_gltf_mesh(target, loaded.device);
        check_triangle(loaded);
    }
    SECTION("a .gltf and its external buffer in a non-ASCII folder") {
        const std::filesystem::path target = folder / std::filesystem::path(u8"三角形.gltf");
        std::filesystem::copy_file(source / "triangle_external.gltf", target);
        std::filesystem::copy_file(source / "triangle_external.bin",
                                   folder / "triangle_external.bin");
        Loaded loaded;
        loaded.model = import_gltf_mesh(target, loaded.device);
        check_triangle(loaded);
    }
}

TEST_CASE("the default scene's node tree is imported with TRS and decomposed matrices",
          "[assets][import][nodes]") {
    const Loaded loaded = import_fixture("nested_nodes.gltf");
    const std::vector<ModelNode>& nodes = loaded.model.nodes;
    // scene 1 (the default) holds Root; the "Unused" node of scene 0 is not imported. Parents
    // precede children, in file order.
    REQUIRE(nodes.size() == 4);
    CHECK(nodes[0].name == "Root");
    CHECK(nodes[1].name == "Arm");
    CHECK(nodes[2].name == "Hand");
    CHECK(nodes[3].name == "Mirror");
    CHECK(nodes[0].parent == -1);
    CHECK(nodes[1].parent == 0);
    CHECK(nodes[2].parent == 0);
    CHECK(nodes[3].parent == 0);
    CHECK(nodes[0].sub_meshes.empty());
    CHECK(nodes[1].sub_meshes == std::vector<std::uint32_t>{0});

    CHECK(nodes[0].translation == aurore::core::Vec3{1, 2, 3});
    CHECK(nodes[0].scale == aurore::core::Vec3{1, 1, 1});

    // Arm: a quarter turn about Z (x,y,z,w = 0,0,sin45,cos45) and uniform scale 2.
    CHECK(nodes[1].rotation.w == Approx(0.7071068F));
    CHECK(nodes[1].rotation.z == Approx(0.7071068F));
    CHECK(nodes[1].rotation.x == Approx(0.0F).margin(1e-6));
    CHECK(nodes[1].scale == aurore::core::Vec3{2, 2, 2});

    // Hand: matrix T(5,6,7) * S(2,3,4) decomposed.
    CHECK(nodes[2].translation == aurore::core::Vec3{5, 6, 7});
    CHECK(nodes[2].scale.x == Approx(2.0F));
    CHECK(nodes[2].scale.y == Approx(3.0F));
    CHECK(nodes[2].scale.z == Approx(4.0F));
    CHECK(nodes[2].rotation.w == Approx(1.0F));
    CHECK(nodes[2].rotation.x == Approx(0.0F).margin(1e-6));

    // Mirror: a reflection about X is carried as a negative X scale, with no rotation.
    CHECK(nodes[3].scale.x == Approx(-1.0F));
    CHECK(nodes[3].scale.y == Approx(1.0F));
    CHECK(nodes[3].scale.z == Approx(1.0F));
    CHECK(nodes[3].rotation.w == Approx(1.0F));

    // All four nodes reference the one stored triangle: a single sub-mesh.
    CHECK(loaded.model.mesh.sub_meshes.size() == 1);
}

TEST_CASE("a matrix combining rotation and reflection decomposes to a negative X scale",
          "[assets][import][nodes]") {
    // The matrix is R_z(90 degrees) * diag(1,-1,1) with translation (1,2,3); columns (0,1,0),
    // (1,0,0), (0,0,1). Its determinant is -1, so the decomposition is scale (-1,1,1) and
    // R_z(-90 degrees): w = cos(-45 degrees), z = sin(-45 degrees).
    const Loaded loaded = import_fixture("matrix_reflection.gltf");
    REQUIRE(loaded.model.nodes.size() == 1);
    const ModelNode& node = loaded.model.nodes[0];
    CHECK(node.translation == aurore::core::Vec3{1, 2, 3});
    CHECK(node.scale.x == Approx(-1.0F));
    CHECK(node.scale.y == Approx(1.0F));
    CHECK(node.scale.z == Approx(1.0F));
    CHECK(node.rotation.w == Approx(0.7071068F));
    CHECK(node.rotation.z == Approx(-0.7071068F));
    CHECK(node.rotation.x == Approx(0.0F).margin(1e-6));
    CHECK(node.rotation.y == Approx(0.0F).margin(1e-6));
}

TEST_CASE("a mesh instanced by two nodes is stored once", "[assets][import][nodes]") {
    const Loaded loaded = import_fixture("instanced.gltf");
    REQUIRE(loaded.model.nodes.size() == 2);
    CHECK(loaded.model.nodes[0].translation == aurore::core::Vec3{1, 0, 0});
    CHECK(loaded.model.nodes[1].translation == aurore::core::Vec3{0, 2, 0});
    CHECK(loaded.model.nodes[0].sub_meshes == std::vector<std::uint32_t>{0});
    CHECK(loaded.model.nodes[1].sub_meshes == std::vector<std::uint32_t>{0});
    CHECK(loaded.model.mesh.sub_meshes.size() == 1);
    CHECK(positions_of(loaded).size() == 3);
    CHECK(indices_of(loaded).size() == 3);
}

TEST_CASE("every primitive is imported with rebased indices, ranges and bounds",
          "[assets][import][submesh]") {
    const Loaded loaded = import_fixture("two_primitives.gltf");
    const MeshAsset& mesh = loaded.model.mesh;

    CHECK(positions_of(loaded).size() == 7);
    CHECK(attributes_of(loaded).size() == 7);
    // The quad's indices {0,1,2,0,2,3} are rebased past the triangle's three vertices.
    CHECK(indices_of(loaded) == Indices{0, 1, 2, 3, 4, 5, 3, 5, 6});
    CHECK(mesh.index_count == 9);

    REQUIRE(mesh.sub_meshes.size() == 2);
    CHECK(mesh.sub_meshes[0].first_index == 0);
    CHECK(mesh.sub_meshes[0].index_count == 3);
    CHECK(mesh.sub_meshes[0].bounds.max == aurore::core::Vec3{1, 1, 0});
    CHECK(mesh.sub_meshes[1].first_index == 3);
    CHECK(mesh.sub_meshes[1].index_count == 6);
    REQUIRE(mesh.sub_meshes[1].bounds.valid);
    CHECK(mesh.sub_meshes[1].bounds.min == aurore::core::Vec3{0, 0, 0});
    CHECK(mesh.sub_meshes[1].bounds.max == aurore::core::Vec3{2, 2, 0});

    // The asset's bounds are the union of its sub-meshes' bounds.
    REQUIRE(mesh.bounds.valid);
    CHECK(mesh.bounds.min == aurore::core::Vec3{0, 0, 0});
    CHECK(mesh.bounds.max == aurore::core::Vec3{2, 2, 0});

    REQUIRE(loaded.model.nodes.size() == 1);
    CHECK(loaded.model.nodes[0].sub_meshes == std::vector<std::uint32_t>{0, 1});
}

TEST_CASE("u8, u16 and u32 indices are widened and rebased", "[assets][import]") {
    const Loaded loaded = import_fixture("index_types.gltf");
    // u8 {2,1,0}, u16 {1,2,0} + 3, u32 {0,2,1} + 6.
    CHECK(indices_of(loaded) == Indices{2, 1, 0, 4, 5, 3, 6, 8, 7});
    CHECK(loaded.model.mesh.sub_meshes.size() == 3);
    CHECK(loaded.model.mesh.sub_meshes[2].first_index == 6);
}

TEST_CASE("a non-indexed primitive gets sequential indices and a missing UV is (0,0)",
          "[assets][import]") {
    const Loaded loaded = import_fixture("non_indexed.gltf");
    CHECK(indices_of(loaded) == Indices{0, 1, 2, 3, 4, 5});
    const auto attributes = attributes_of(loaded);
    REQUIRE(attributes.size() == 6);
    check_normal(attributes[0], 0, 0, 1);
    check_normal(attributes[3], 0, 0, -1);
    for (const auto& vertex : attributes) {
        check_uv(vertex, 0, 0);
    }
}

TEST_CASE("a missing NORMAL gets flat face normals on de-indexed vertices", "[assets][import]") {
    const Loaded loaded = import_fixture("flat_normals.gltf");
    const MeshAsset& mesh = loaded.model.mesh;

    // The roof's two triangles {p0,p1,p2} and {p0,p2,p3} own six vertices each with its own
    // normal; the degenerate third triangle has no direction and gets +Y.
    CHECK(positions_of(loaded) == std::vector<Position>{{0, 0, 0},
                                                        {1, 0, 0},
                                                        {0, 1, 0},
                                                        {0, 0, 0},
                                                        {0, 1, 0},
                                                        {0, 0, 1},
                                                        {0, 0, 0},
                                                        {1, 0, 0},
                                                        {2, 0, 0}});
    CHECK(indices_of(loaded) == Indices{0, 1, 2, 3, 4, 5, 6, 7, 8});
    const auto attributes = attributes_of(loaded);
    REQUIRE(attributes.size() == 9);
    for (std::size_t i = 0; i < 3; ++i) {
        check_normal(attributes[i], 0, 0, 1);
    }
    for (std::size_t i = 3; i < 6; ++i) {
        check_normal(attributes[i], 1, 0, 0);
    }
    for (std::size_t i = 6; i < 9; ++i) {
        check_normal(attributes[i], 0, 1, 0);
    }
    // UVs follow the source vertices: p0, p1, p2, p0, p2, p3.
    check_uv(attributes[0], 0, 0);
    check_uv(attributes[1], 1, 0);
    check_uv(attributes[2], 0, 1);
    check_uv(attributes[3], 0, 0);
    check_uv(attributes[4], 0, 1);
    check_uv(attributes[5], 1, 1);

    REQUIRE(mesh.sub_meshes.size() == 2);
    CHECK(mesh.sub_meshes[0].index_count == 6);
    CHECK(mesh.sub_meshes[1].first_index == 6);
    CHECK(mesh.sub_meshes[1].index_count == 3);
    // Bounds come from the source positions, not the duplicated ones.
    CHECK(mesh.sub_meshes[0].bounds.max == aurore::core::Vec3{1, 1, 1});
}

TEST_CASE("normalized u8 and u16 UVs decode to [0,1]", "[assets][import]") {
    const Loaded loaded = import_fixture("normalized_uv.gltf");
    const auto attributes = attributes_of(loaded);
    REQUIRE(attributes.size() == 6);
    check_uv(attributes[0], 0, 0);
    check_uv(attributes[1], 1, 0);
    check_uv(attributes[2], 51.0F / 255.0F, 102.0F / 255.0F); // 0.2, 0.4
    check_uv(attributes[3], 0, 0);
    check_uv(attributes[4], 1, 0);
    check_uv(attributes[5], 13107.0F / 65535.0F, 39321.0F / 65535.0F); // 0.2, 0.6
}

TEST_CASE("a file with meshes but no nodes gets one root per mesh", "[assets][import][nodes]") {
    const Loaded loaded = import_fixture("meshes_only.gltf");
    REQUIRE(loaded.model.nodes.size() == 1);
    CHECK(loaded.model.nodes[0].name == "Lone");
    CHECK(loaded.model.nodes[0].parent == -1);
    CHECK(loaded.model.nodes[0].sub_meshes == std::vector<std::uint32_t>{0});
    CHECK(loaded.model.mesh.index_count == 3);
}

TEST_CASE("cameras, lights, materials, textures and images warn but never fail",
          "[assets][import][warnings]") {
    const Loaded loaded = import_fixture("warnings.gltf");
    check_triangle(loaded);
    const auto& warnings = loaded.model.warnings;
    const auto mentions = [&](const std::string& text) {
        return std::ranges::any_of(
            warnings, [&](const std::string& w) { return w.find(text) != std::string::npos; });
    };
    CHECK(mentions("camera"));
    CHECK(mentions("KHR_lights_punctual"));
    CHECK(mentions("2 node(s) have neither a mesh nor children")); // "Cam" and "Empty"
    CHECK(mentions("1 material(s), 1 texture(s) and 1 image(s) ignored"));
    CHECK(loaded.model.nodes.size() == 3);
}

TEST_CASE("every unsupported input is refused with its own kind, naming the file, before any "
          "GPU buffer exists",
          "[assets][import][reject]") {
    struct Case {
        const char* file;
        ImportErrorKind kind;
    };
    const std::array<Case, 23> cases{{
        {"reject_skin.gltf", ImportErrorKind::Skin},
        {"reject_animation.gltf", ImportErrorKind::Animation},
        {"reject_morph_targets.gltf", ImportErrorKind::MorphTargets},
        {"reject_sparse.gltf", ImportErrorKind::SparseAccessor},
        {"reject_required_extension.gltf", ImportErrorKind::RequiredExtension},
        {"reject_missing_buffer.gltf", ImportErrorKind::MissingBuffer},
        {"reject_malformed.gltf", ImportErrorKind::Malformed},
        {"reject_line_primitive.gltf", ImportErrorKind::PrimitiveMode},
        {"reject_no_geometry.gltf", ImportErrorKind::NoGeometry},
        {"reject_index_out_of_range.gltf", ImportErrorKind::IndexOutOfRange},
        {"reject_partial_triangle.gltf", ImportErrorKind::InvalidPrimitive},
        {"reject_position_format.gltf", ImportErrorKind::InvalidAttribute},
        {"reject_normal_count_mismatch.gltf", ImportErrorKind::InvalidAttribute},
        // Malformed data must be a refusal, never an out-of-bounds read or a bare exception.
        {"reject_accessor_out_of_bounds.gltf", ImportErrorKind::Malformed},
        {"reject_view_offset_wraps.gltf", ImportErrorKind::Malformed},
        {"reject_stride_smaller_than_element.gltf", ImportErrorKind::Malformed},
        {"reject_bad_accessor_index.gltf", ImportErrorKind::Malformed},
        {"reject_bad_index_accessor.gltf", ImportErrorKind::Malformed},
        {"reject_node_reached_twice.gltf", ImportErrorKind::Malformed},
        {"reject_node_cycle.gltf", ImportErrorKind::Malformed},
        {"reject_bad_node_index.gltf", ImportErrorKind::Malformed},
        {"reject_bad_mesh_index.gltf", ImportErrorKind::Malformed},
        {"reject_bad_default_scene.gltf", ImportErrorKind::Malformed},
    }};
    for (const Case& c : cases) {
        DYNAMIC_SECTION(c.file) {
            const FixtureDir fixtures;
            const std::filesystem::path path = fixtures.copy(c.file);
            CountingDevice device;
            try {
                (void)import_gltf_mesh(path, device);
                FAIL("expected an ImportError");
            } catch (const ImportError& error) {
                CHECK(error.kind() == c.kind);
                CHECK_THAT(error.what(), ContainsSubstring(c.file));
                CHECK(error.path() == path);
                CHECK_FALSE(error.detail().empty());
            }
            CHECK(device.buffers_created() == 0);
            CHECK(device.live_buffers() == 0);
        }
    }
}

TEST_CASE("a missing file is refused as malformed", "[assets][import][reject]") {
    const FixtureDir fixtures;
    CountingDevice device;
    try {
        (void)import_gltf_mesh(fixtures.dir.root / "absent.glb", device);
        FAIL("expected an ImportError");
    } catch (const ImportError& error) {
        CHECK(error.kind() == ImportErrorKind::Malformed);
        CHECK_THAT(error.what(), ContainsSubstring("absent.glb"));
    }
    CHECK(device.buffers_created() == 0);
}

TEST_CASE("a GPU failure at any upload step destroys every buffer created for the import",
          "[assets][import][lifetime]") {
    const FixtureDir fixtures;
    const std::filesystem::path path = fixtures.copy("two_primitives.gltf");

    // The import creates three buffers and uploads to each; fail each creation and each upload in
    // turn. The exception is the device's own, and nothing stays alive.
    for (std::size_t step = 1; step <= 3; ++step) {
        for (const bool at_upload : {false, true}) {
            CAPTURE(step, at_upload);
            CountingDevice device;
            if (at_upload) {
                device.fail_upload_at(step);
            } else {
                device.fail_creation_at(step);
            }
            try {
                (void)import_gltf_mesh(path, device);
                FAIL("expected the device failure to propagate");
            } catch (const ImportError&) {
                FAIL("a device failure is not an ImportError");
            } catch (const std::runtime_error&) {
                SUCCEED();
            }
            CHECK(device.live_buffers() == 0);
        }
    }

    // A retry on a healthy device still works.
    CountingDevice device;
    CHECK_NOTHROW(import_gltf_mesh(path, device));
    CHECK(device.live_buffers() == 3);
}

TEST_CASE("find_sub_mesh selects by exact first_index and never a different range",
          "[assets][submesh]") {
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
