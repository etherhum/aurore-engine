#include <aurore/assets/gltf_mesh_importer.hpp>
#include <aurore/assets/mesh_data.hpp>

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

#include "project_test_support.hpp"

using aurore::assets::import_gltf_mesh;
using aurore::assets::ImportedModel;
using aurore::assets::ImportError;
using aurore::assets::ImportErrorKind;
using aurore::assets::MeshAttributeVertex;
using aurore::assets::MeshData;
using aurore::assets::ModelNode;
using aurore::test::TempDir;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace {

using Position = std::array<float, 3>;
using Indices = std::vector<std::uint32_t>;

// The project-authored fixtures live outside any project's Assets/ and are copied into a temp
// directory first: importing writes nothing today, but callers (SceneAssets) write sidecars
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
    ImportedModel model;
};

Loaded import_fixture(const std::string& name) {
    const FixtureDir fixtures;
    const std::filesystem::path path =
        fixtures.copy(name, name == "triangle_external.gltf"
                                ? std::initializer_list<std::string>{"triangle_external.bin"}
                                : std::initializer_list<std::string>{});
    Loaded loaded;
    loaded.model = import_gltf_mesh(path);
    return loaded;
}

std::vector<Position> positions_of(const Loaded& loaded) {
    return loaded.model.mesh.positions;
}
std::vector<MeshAttributeVertex> attributes_of(const Loaded& loaded) {
    return loaded.model.mesh.attributes;
}
Indices indices_of(const Loaded& loaded) {
    return loaded.model.mesh.indices;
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
    const MeshData& mesh = loaded.model.mesh;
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
    CHECK(mesh.indices.size() == 3);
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
        loaded.model = import_gltf_mesh(target);
        check_triangle(loaded);
    }
    SECTION("a .gltf and its external buffer in a non-ASCII folder") {
        const std::filesystem::path target = folder / std::filesystem::path(u8"三角形.gltf");
        std::filesystem::copy_file(source / "triangle_external.gltf", target);
        std::filesystem::copy_file(source / "triangle_external.bin",
                                   folder / "triangle_external.bin");
        Loaded loaded;
        loaded.model = import_gltf_mesh(target);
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
    const MeshData& mesh = loaded.model.mesh;

    CHECK(positions_of(loaded).size() == 7);
    CHECK(attributes_of(loaded).size() == 7);
    // The quad's indices {0,1,2,0,2,3} are rebased past the triangle's three vertices.
    CHECK(indices_of(loaded) == Indices{0, 1, 2, 3, 4, 5, 3, 5, 6});
    CHECK(mesh.indices.size() == 9);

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
    const MeshData& mesh = loaded.model.mesh;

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
    CHECK(loaded.model.mesh.indices.size() == 3);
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
        {"reject_skin.gltf", ImportErrorKind::InvalidAttribute},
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
            try {
                (void)import_gltf_mesh(path);
                FAIL("expected an ImportError");
            } catch (const ImportError& error) {
                CHECK(error.kind() == c.kind);
                CHECK_THAT(error.what(), ContainsSubstring(c.file));
                CHECK(error.path() == path);
                CHECK_FALSE(error.detail().empty());
            }
        }
    }
}

TEST_CASE("a missing file is refused as malformed", "[assets][import][reject]") {
    const FixtureDir fixtures;
    try {
        (void)import_gltf_mesh(fixtures.dir.root / "absent.glb");
        FAIL("expected an ImportError");
    } catch (const ImportError& error) {
        CHECK(error.kind() == ImportErrorKind::Malformed);
        CHECK_THAT(error.what(), ContainsSubstring("absent.glb"));
    }
}
