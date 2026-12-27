#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

#include "../editor/asset_import.hpp"
#include "../editor/demo_color.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::MeshAsset;
using aurore::assets::ModelNode;
using aurore::assets::SubMesh;
using aurore::core::AssetId;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Name;
using aurore::editor::build_model_snapshot;
using aurore::editor::DemoColor;
using aurore::editor::EditHistory;
using aurore::editor::import_model;
using aurore::editor::SceneAssets;
using aurore::editor::SelectionState;
using aurore::scene_io::Scene;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using aurore::world::Children;
using aurore::world::MeshRenderer;
using aurore::world::Parent;
using aurore::world::Transform;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace {

const std::filesystem::path kFixtures = AURORE_GLTF_FIXTURES_DIR;

// An editor session over a temp project plus a separate folder standing for "outside the project".
struct Session {
    TempDir project_dir{"aurore_editor_import_"};
    TempDir outside{"aurore_editor_outside_"};
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    Scene scene;
    SelectionState selection;
    EditHistory history;

    Session() {
        aurore::test::write_project(project_dir.root, "Import");
        manager.database.open_project(aurore::assets::load_project(project_dir.root).value());
    }

    [[nodiscard]] std::filesystem::path assets() const {
        return project_dir.root / "Assets";
    }
    // Copies a fixture to the outside folder and returns the copy.
    [[nodiscard]] std::filesystem::path outside_copy(const std::string& name) const {
        const std::filesystem::path target = outside.root / name;
        std::filesystem::copy_file(kFixtures / name, target);
        return target;
    }
    [[nodiscard]] std::size_t entity_count() {
        std::size_t count = 0;
        for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
            static_cast<void>(entity);
            static_cast<void>(transform);
            ++count;
        }
        return count;
    }
    [[nodiscard]] Entity find_named(const std::string& name) {
        for (auto [entity, component] : aurore::ecs::View<Name>(scene.registry())) {
            if (component.value == name) {
                return entity;
            }
        }
        return kNullEntity;
    }
    [[nodiscard]] std::vector<std::string> child_names(Entity parent) {
        std::vector<std::string> names;
        if (!scene.registry().has<Children>(parent)) {
            return names;
        }
        for (const Entity child : scene.registry().get<Children>(parent).children) {
            names.push_back(scene.registry().has<Name>(child)
                                ? scene.registry().get<Name>(child).value
                                : std::string());
        }
        return names;
    }
    [[nodiscard]] Entity parent_of(Entity entity) {
        return scene.registry().has<Parent>(entity) ? scene.registry().get<Parent>(entity).parent
                                                    : kNullEntity;
    }
};

std::string file_text(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// A two-primitive model asset for the pure snapshot tests: sub-meshes start at 0 and 3.
MeshAsset two_primitive_mesh() {
    MeshAsset mesh;
    mesh.index_count = 9;
    mesh.sub_meshes = {SubMesh{.first_index = 0, .index_count = 3},
                       SubMesh{.first_index = 3, .index_count = 6}};
    return mesh;
}

} // namespace

TEST_CASE("build_model_snapshot turns the node tree into one entity per node", "[editor][import]") {
    const AssetId id = AssetId::generate();
    const MeshAsset mesh = two_primitive_mesh();

    SECTION("a single root node is the subtree root, with its TRS, name and mesh") {
        ModelNode root;
        root.name = "  Rock\x01 ";
        root.translation = {1.0F, 2.0F, 3.0F};
        root.scale = {2.0F, 2.0F, 2.0F};
        root.sub_meshes = {1};
        const auto snapshot = build_model_snapshot(mesh, {root}, id, "stem");

        CHECK(snapshot.components.at("Name") == "Rock"); // normalized
        CHECK(snapshot.components.at("Transform").at("position") ==
              nlohmann::json::array({1.0F, 2.0F, 3.0F}));
        CHECK(snapshot.components.at("Transform").at("scale") ==
              nlohmann::json::array({2.0F, 2.0F, 2.0F}));
        CHECK(snapshot.components.at("MeshRenderer").at("mesh").get<AssetId>() == id);
        CHECK(snapshot.components.at("MeshRenderer").at("first_index") == 3); // sub-mesh 1
        CHECK(snapshot.color.has_value());
        CHECK(snapshot.children.empty());
    }
    SECTION("an unnamed single root takes the file stem; an unnamed child stays unnamed") {
        ModelNode root;
        ModelNode child;
        child.parent = 0;
        const auto snapshot = build_model_snapshot(mesh, {root, child}, id, "castle");
        CHECK(snapshot.components.at("Name") == "castle");
        REQUIRE(snapshot.children.size() == 1);
        CHECK_FALSE(snapshot.children.front().components.contains("Name"));
        // A group node carries no mesh and no color (nothing to draw).
        CHECK_FALSE(snapshot.components.contains("MeshRenderer"));
        CHECK_FALSE(snapshot.color.has_value());
    }
    SECTION("several root nodes get one stem-named identity root") {
        ModelNode a;
        a.name = "A";
        a.sub_meshes = {0};
        ModelNode b;
        b.name = "B";
        b.sub_meshes = {0};
        const auto snapshot = build_model_snapshot(mesh, {a, b}, id, "pair");
        CHECK(snapshot.components.at("Name") == "pair");
        CHECK_FALSE(snapshot.components.contains("MeshRenderer"));
        REQUIRE(snapshot.children.size() == 2);
        CHECK(snapshot.children[0].components.at("Name") == "A");
        CHECK(snapshot.children[1].components.at("Name") == "B");
    }
    SECTION(
        "a node with several primitives gets one child per primitive, before its own children") {
        ModelNode parent;
        parent.name = "Pair";
        parent.sub_meshes = {0, 1};
        ModelNode child;
        child.name = "Kid";
        child.parent = 0;
        const auto snapshot = build_model_snapshot(mesh, {parent, child}, id, "m");
        CHECK_FALSE(snapshot.components.contains("MeshRenderer"));
        REQUIRE(snapshot.children.size() == 3);
        CHECK(snapshot.children[0].components.at("Name") == "Primitive 0");
        CHECK(snapshot.children[0].components.at("MeshRenderer").at("first_index") == 0);
        CHECK(snapshot.children[1].components.at("Name") == "Primitive 1");
        CHECK(snapshot.children[1].components.at("MeshRenderer").at("first_index") == 3);
        CHECK(snapshot.children[2].components.at("Name") == "Kid");
    }
    SECTION("no nodes: nothing to place") {
        CHECK(build_model_snapshot(mesh, {}, id, "x").components.empty());
    }
    SECTION("a node naming a sub-mesh the mesh does not have is an error, not a wrong draw") {
        ModelNode bad;
        bad.sub_meshes = {2};
        CHECK_THROWS(build_model_snapshot(mesh, {bad}, id, "x"));
    }
}

TEST_CASE("Importing a GLB from outside copies it into the project and places it",
          "[editor][import]") {
    Session s;
    const auto source = s.outside_copy("triangle.glb");

    const auto result = import_model(s.manager, s.scene, s.selection, s.history, source);

    REQUIRE(result.ok);
    CHECK_THAT(result.message, ContainsSubstring("Imported triangle.glb"));
    const auto copied = s.assets() / "Models" / "triangle" / "triangle.glb";
    CHECK(std::filesystem::exists(copied));
    CHECK(std::filesystem::exists(copied.string() + ".meta.json"));
    CHECK(file_text(copied) == file_text(source));
    CHECK(std::filesystem::exists(source)); // copied, not moved
    CHECK(s.manager.database.resolve_path("Models/triangle/triangle.glb") == result.id);

    // The placed entity: named after the glTF node, drawn from sub-mesh 0, colored, selected.
    REQUIRE(s.entity_count() == 1);
    const Entity tri = s.find_named("Tri");
    REQUIRE(tri != kNullEntity);
    CHECK(result.root == tri);
    CHECK(s.selection.selected(s.scene.registry()) == tri);
    const auto& renderer = s.scene.registry().get<MeshRenderer>(tri);
    CHECK(renderer.mesh == result.id);
    CHECK(renderer.first_index == 0);
    CHECK(s.scene.registry().has<DemoColor>(tri));
    CHECK(s.device.buffers_created() == 3);

    SECTION("one undo removes the placement, redo brings it back; the project asset stays") {
        REQUIRE(s.history.undo_count() == 1);
        REQUIRE(s.history.undo(s.scene, s.selection));
        CHECK(s.entity_count() == 0);
        CHECK(s.selection.selected(s.scene.registry()) == kNullEntity);
        CHECK(std::filesystem::exists(copied));
        CHECK(s.manager.find(result.id) != nullptr);

        REQUIRE(s.history.redo(s.scene, s.selection));
        REQUIRE(s.entity_count() == 1);
        const Entity again = s.find_named("Tri");
        REQUIRE(again != kNullEntity);
        CHECK(s.scene.registry().get<MeshRenderer>(again).mesh == result.id);
        CHECK(s.scene.registry().has<DemoColor>(again));
    }
}

TEST_CASE("A nested model becomes an editable hierarchy in one undo step", "[editor][import]") {
    Session s;
    const auto result = import_model(s.manager, s.scene, s.selection, s.history,
                                     s.outside_copy("nested_nodes.gltf"));
    REQUIRE(result.ok);

    // The fixture's default scene is Root -> {Arm, Hand, Mirror}; "Unused" is not in it.
    CHECK(s.entity_count() == 4);
    const Entity root = s.find_named("Root");
    REQUIRE(root != kNullEntity);
    CHECK(result.root == root);
    CHECK(s.child_names(root) == std::vector<std::string>{"Arm", "Hand", "Mirror"});
    CHECK(s.find_named("Unused") == kNullEntity);

    const auto& root_transform = s.scene.registry().get<Transform>(root);
    CHECK(root_transform.position.x == Approx(1.0F));
    CHECK(root_transform.position.y == Approx(2.0F));
    CHECK(root_transform.position.z == Approx(3.0F));
    CHECK_FALSE(s.scene.registry().has<MeshRenderer>(root)); // a pure group

    const Entity arm = s.find_named("Arm");
    const auto& arm_transform = s.scene.registry().get<Transform>(arm);
    CHECK(arm_transform.scale.x == Approx(2.0F));
    CHECK(arm_transform.rotation.z == Approx(0.70710678F).margin(1e-5));
    CHECK(arm_transform.rotation.w == Approx(0.70710678F).margin(1e-5));
    CHECK(s.parent_of(arm) == root);

    // `matrix` was decomposed: translation (5,6,7), scale (2,3,4).
    const auto& hand_transform = s.scene.registry().get<Transform>(s.find_named("Hand"));
    CHECK(hand_transform.position.x == Approx(5.0F));
    CHECK(hand_transform.position.y == Approx(6.0F));
    CHECK(hand_transform.position.z == Approx(7.0F));
    CHECK(hand_transform.scale.x == Approx(2.0F));
    CHECK(hand_transform.scale.y == Approx(3.0F));
    CHECK(hand_transform.scale.z == Approx(4.0F));

    // The mesh-carrying nodes all reference the one imported asset.
    for (const char* name : {"Arm", "Hand", "Mirror"}) {
        const Entity entity = s.find_named(name);
        REQUIRE(s.scene.registry().has<MeshRenderer>(entity));
        CHECK(s.scene.registry().get<MeshRenderer>(entity).mesh == result.id);
        CHECK(s.scene.registry().has<DemoColor>(entity));
    }
    CHECK(s.device.buffers_created() == 3);

    REQUIRE(s.history.undo_count() == 1);
    REQUIRE(s.history.undo(s.scene, s.selection));
    CHECK(s.entity_count() == 0);
    REQUIRE(s.history.redo(s.scene, s.selection));
    CHECK(s.entity_count() == 4);
    CHECK(s.child_names(s.find_named("Root")) == std::vector<std::string>{"Arm", "Hand", "Mirror"});
}

TEST_CASE("A node with several primitives and a file with several roots place as designed",
          "[editor][import]") {
    SECTION("two primitives under one node") {
        Session s;
        const auto result = import_model(s.manager, s.scene, s.selection, s.history,
                                         s.outside_copy("two_primitives.gltf"));
        REQUIRE(result.ok);
        const Entity pair = s.find_named("Pair");
        REQUIRE(pair != kNullEntity);
        CHECK_FALSE(s.scene.registry().has<MeshRenderer>(pair));
        CHECK(s.child_names(pair) == std::vector<std::string>{"Primitive 0", "Primitive 1"});
        // Hand-computed: the triangle is indices 0..2, the quad's two triangles start at 3.
        CHECK(s.scene.registry().get<MeshRenderer>(s.find_named("Primitive 0")).first_index == 0);
        CHECK(s.scene.registry().get<MeshRenderer>(s.find_named("Primitive 1")).first_index == 3);
        CHECK(s.entity_count() == 3);
    }
    SECTION("two root nodes under a stem-named root") {
        Session s;
        const auto result = import_model(s.manager, s.scene, s.selection, s.history,
                                         s.outside_copy("instanced.gltf"));
        REQUIRE(result.ok);
        const Entity root = s.find_named("instanced");
        REQUIRE(root != kNullEntity);
        CHECK(result.root == root);
        CHECK(s.child_names(root) == std::vector<std::string>{"A", "B"});
        // The instanced mesh is one asset: both nodes draw the same sub-mesh of the same id.
        const auto& a = s.scene.registry().get<MeshRenderer>(s.find_named("A"));
        const auto& b = s.scene.registry().get<MeshRenderer>(s.find_named("B"));
        CHECK(a.mesh == b.mesh);
        CHECK(a.first_index == b.first_index);
        CHECK(s.device.buffers_created() == 3);
    }
}

TEST_CASE("The imported subtree becomes a child of the current selection", "[editor][import]") {
    Session s;
    const Entity group = s.history.create(s.scene, s.selection, kNullEntity);
    REQUIRE(group != kNullEntity);
    REQUIRE(s.selection.selected(s.scene.registry()) == group);

    const auto result =
        import_model(s.manager, s.scene, s.selection, s.history, s.outside_copy("triangle.glb"));
    REQUIRE(result.ok);
    CHECK(s.parent_of(result.root) == group);
    CHECK(s.selection.selected(s.scene.registry()) == result.root);
    CHECK(s.history.undo_count() == 2); // create + import: the import is ONE entry

    REQUIRE(s.history.undo(s.scene, s.selection));
    CHECK(s.entity_count() == 1); // only the group is left
}

TEST_CASE("A .gltf brings its external buffer along", "[editor][import]") {
    Session s;
    const auto source = s.outside_copy("triangle_external.gltf");
    std::filesystem::copy_file(kFixtures / "triangle_external.bin",
                               s.outside.root / "triangle_external.bin");

    const auto result = import_model(s.manager, s.scene, s.selection, s.history, source);

    REQUIRE(result.ok);
    const auto folder = s.assets() / "Models" / "triangle_external";
    CHECK(std::filesystem::exists(folder / "triangle_external.gltf"));
    CHECK(std::filesystem::exists(folder / "triangle_external.bin"));
    CHECK(file_text(folder / "triangle_external.bin") ==
          file_text(kFixtures / "triangle_external.bin"));
    // The copy is self-sufficient: a fresh manager resolves and imports it from the project alone.
    CountingDevice other_device;
    aurore::assets::AssetDatabase other_db;
    aurore::residency::ResidencyManager other_gpu{other_device, other_db,
                                                  aurore::core::jobs::engine_pool()};
    SceneAssets other{other_db, other_gpu};
    other.database.open_project(aurore::assets::load_project(s.project_dir.root).value());
    CHECK(other.resolve(result.id).ok());
}

TEST_CASE("A file inside the project is imported in place and re-importing reuses its id",
          "[editor][import]") {
    Session s;
    const auto in_project = s.assets() / "Props" / "tri.glb";
    std::filesystem::create_directories(in_project.parent_path());
    std::filesystem::copy_file(kFixtures / "triangle.glb", in_project);

    const auto first = import_model(s.manager, s.scene, s.selection, s.history, in_project);
    REQUIRE(first.ok);
    CHECK(std::filesystem::exists(in_project.string() + ".meta.json"));
    CHECK_FALSE(std::filesystem::exists(s.assets() / "Models")); // no copy

    const auto second = import_model(s.manager, s.scene, s.selection, s.history, in_project);
    REQUIRE(second.ok);
    CHECK(second.id == first.id);
    CHECK(s.device.buffers_created() == 3); // uploaded once
    CHECK(s.entity_count() == 2);           // placed twice
    CHECK(s.history.undo_count() == 2);
}

TEST_CASE("A refused file changes nothing and names the cause", "[editor][import]") {
    Session s;
    const Entity keep = s.history.create(s.scene, s.selection, kNullEntity);
    const std::size_t undo_before = s.history.undo_count();
    const std::uint64_t epoch_before = s.selection.scene_epoch();

    for (const char* name : {"reject_skin.gltf", "reject_animation.gltf", "reject_malformed.gltf",
                             "reject_line_primitive.gltf", "reject_required_extension.gltf"}) {
        INFO(name);
        const auto result =
            import_model(s.manager, s.scene, s.selection, s.history, s.outside_copy(name));

        CHECK_FALSE(result.ok);
        CHECK_THAT(result.message, ContainsSubstring("Import failed"));
        CHECK_THAT(result.message, ContainsSubstring(name)); // names the file
        CHECK(result.root == kNullEntity);
        CHECK(s.entity_count() == 1);
        CHECK(s.history.undo_count() == undo_before);
        CHECK(s.selection.selected(s.scene.registry()) == keep);
        CHECK(s.selection.scene_epoch() == epoch_before);
        CHECK_FALSE(std::filesystem::exists(s.assets() / "Models")); // nothing copied
        CHECK(s.manager.database.catalog().size() == 0);
        CHECK(s.device.buffers_created() == 0);
    }
}

TEST_CASE("Importing a character places one entity with a child for each material",
          "[editor][import][skin]") {
    Session s;
    const auto source = std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" /
                        "Characters" / "Mannequin" / "UAL1_Standard.glb";
    const auto result = import_model(s.manager, s.scene, s.selection, s.history, source);

    REQUIRE(result.ok);
    CHECK(s.entity_count() == 3); // no entity for a bone or for the armature
    CHECK(s.scene.registry().get<Name>(result.root).value == "Mannequin");
    CHECK(s.scene.registry().get<Transform>(result.root).scale == aurore::core::Vec3{1.0F});
    REQUIRE(s.manager.find(result.id) != nullptr);
    CHECK(s.manager.find(result.id)->skin_buffer.valid());
}

TEST_CASE("The cause is specific for the common unsupported inputs", "[editor][import]") {
    Session s;
    const auto message = [&](const char* name) {
        return import_model(s.manager, s.scene, s.selection, s.history, s.outside_copy(name))
            .message;
    };
    // The wording is the importer's cause text, which is not part of any file name above.
    CHECK_THAT(message("reject_skin.gltf"), ContainsSubstring("has no JOINTS_0"));
    CHECK_THAT(message("reject_animation.gltf"), ContainsSubstring("animation without a skin"));
    CHECK_THAT(message("reject_missing_buffer.gltf"),
               ContainsSubstring("does_not_exist.bin' does not exist"));
    CHECK_THAT(message("reject_required_extension.gltf"),
               ContainsSubstring("required extension is not supported"));
}

TEST_CASE("A copy never overwrites: an existing destination is refused untouched",
          "[editor][import]") {
    Session s;
    const auto source = s.outside_copy("triangle.glb");
    REQUIRE(import_model(s.manager, s.scene, s.selection, s.history, source).ok);
    const auto copied = s.assets() / "Models" / "triangle" / "triangle.glb";
    const std::string before = file_text(copied);
    const std::size_t undo_before = s.history.undo_count();
    const std::size_t entities_before = s.entity_count();

    const auto again = import_model(s.manager, s.scene, s.selection, s.history, source);

    CHECK_FALSE(again.ok);
    CHECK_THAT(again.message, ContainsSubstring("already exists"));
    CHECK(file_text(copied) == before);
    CHECK(s.history.undo_count() == undo_before);
    CHECK(s.entity_count() == entities_before);
}

TEST_CASE("A buffer outside the model's folder is refused before anything is copied",
          "[editor][import]") {
    Session s;
    // <outside>/model/m.gltf pointing at ../shared.bin
    std::string text = file_text(kFixtures / "triangle_external.gltf");
    const std::string original = "triangle_external.bin";
    const std::size_t at = text.find(original);
    REQUIRE(at != std::string::npos);
    text.replace(at, original.size(), "../shared.bin");
    const auto model = s.outside.root / "model" / "m.gltf";
    aurore::test::write_text_file(model, text);
    std::filesystem::copy_file(kFixtures / "triangle_external.bin", s.outside.root / "shared.bin");

    const auto result = import_model(s.manager, s.scene, s.selection, s.history, model);

    CHECK_FALSE(result.ok);
    CHECK_THAT(result.message, ContainsSubstring("outside the model's folder"));
    CHECK_FALSE(std::filesystem::exists(s.assets() / "Models"));
    CHECK(s.entity_count() == 0);
    CHECK(s.history.undo_count() == 0);

    SECTION("the same model imports in place, where nothing has to be copied") {
        const auto in_project = s.assets() / "m" / "m.gltf";
        std::filesystem::create_directories(in_project.parent_path());
        std::filesystem::copy_file(model, in_project);
        std::filesystem::copy_file(s.outside.root / "shared.bin", s.assets() / "shared.bin");
        const auto placed = import_model(s.manager, s.scene, s.selection, s.history, in_project);
        CHECK(placed.ok);
    }
}

TEST_CASE("A failure after the copy removes everything this import created", "[editor][import]") {
    Session s;
    s.device.fail_creation_at(2); // the second buffer of the upload fails
    const auto result =
        import_model(s.manager, s.scene, s.selection, s.history, s.outside_copy("triangle.glb"));

    CHECK_FALSE(result.ok);
    CHECK_THAT(result.message, ContainsSubstring("Import failed"));
    CHECK_FALSE(std::filesystem::exists(s.assets() / "Models")); // folders it created are gone too
    CHECK(s.device.live_buffers() == 0);
    CHECK(s.manager.database.catalog().size() == 0);
    CHECK(s.entity_count() == 0);
    CHECK(s.history.undo_count() == 0);

    // The next attempt is clean (the failure injection fired once).
    const auto retry =
        import_model(s.manager, s.scene, s.selection, s.history, s.outside.root / "triangle.glb");
    CHECK(retry.ok);
}

TEST_CASE("A rollback removes only what this import created", "[editor][import]") {
    Session s;
    REQUIRE(import_model(s.manager, s.scene, s.selection, s.history, s.outside_copy("triangle.glb"))
                .ok);
    const auto first_model = s.assets() / "Models" / "triangle" / "triangle.glb";
    REQUIRE(std::filesystem::exists(first_model));
    const std::string first_bytes = file_text(first_model);

    // Three buffers were created so far; the next import's first creation (the 4th) fails.
    s.device.fail_creation_at(4);
    const auto failed = import_model(s.manager, s.scene, s.selection, s.history,
                                     s.outside_copy("two_primitives.gltf"));

    CHECK_FALSE(failed.ok);
    CHECK_FALSE(std::filesystem::exists(s.assets() / "Models" / "two_primitives"));
    CHECK(std::filesystem::exists(s.assets() / "Models")); // it was not this import's to remove
    CHECK(file_text(first_model) == first_bytes);
    CHECK(std::filesystem::exists(first_model.string() + ".meta.json"));
    CHECK(s.history.undo_count() == 1);
    CHECK(s.entity_count() == 1);
}

TEST_CASE("An existing destination folder with other files does not block a copy",
          "[editor][import]") {
    Session s;
    const auto folder = s.assets() / "Models" / "triangle";
    aurore::test::write_text_file(folder / "notes.txt", "keep me");

    const auto result =
        import_model(s.manager, s.scene, s.selection, s.history, s.outside_copy("triangle.glb"));

    REQUIRE(result.ok);
    CHECK(std::filesystem::exists(folder / "triangle.glb"));
    CHECK(file_text(folder / "notes.txt") == "keep me");
}

TEST_CASE("A failed in-place import leaves the file alone and writes no sidecar",
          "[editor][import]") {
    Session s;
    const auto in_project = s.assets() / "Props" / "tri.glb";
    std::filesystem::create_directories(in_project.parent_path());
    std::filesystem::copy_file(kFixtures / "triangle.glb", in_project);
    s.device.fail_creation_at(1);

    const auto result = import_model(s.manager, s.scene, s.selection, s.history, in_project);

    CHECK_FALSE(result.ok);
    CHECK(std::filesystem::exists(in_project));
    CHECK_FALSE(std::filesystem::exists(in_project.string() + ".meta.json"));
    CHECK(s.manager.database.catalog().size() == 0);
    CHECK(s.entity_count() == 0);
    CHECK(s.history.undo_count() == 0);
}

TEST_CASE("Undo, redo and undo again keep removing and restoring the whole hierarchy",
          "[editor][import]") {
    Session s;
    REQUIRE(import_model(s.manager, s.scene, s.selection, s.history,
                         s.outside_copy("nested_nodes.gltf"))
                .ok);
    REQUIRE(s.entity_count() == 4);

    REQUIRE(s.history.undo(s.scene, s.selection));
    CHECK(s.entity_count() == 0);
    REQUIRE(s.history.redo(s.scene, s.selection));
    CHECK(s.entity_count() == 4);
    REQUIRE(s.history.undo(s.scene, s.selection)); // uses the root handle rewritten by the redo
    CHECK(s.entity_count() == 0);
    REQUIRE(s.history.redo(s.scene, s.selection));
    CHECK(s.entity_count() == 4);
    CHECK(s.child_names(s.find_named("Root")) == std::vector<std::string>{"Arm", "Hand", "Mirror"});
}

TEST_CASE("Importing without an open project fails cleanly", "[editor][import]") {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    Scene scene;
    SelectionState selection;
    EditHistory history;
    const TempDir outside("aurore_editor_noproject_");
    const auto source = outside.root / "triangle.glb";
    std::filesystem::copy_file(kFixtures / "triangle.glb", source);

    const auto result = import_model(manager, scene, selection, history, source);

    CHECK_FALSE(result.ok);
    CHECK_THAT(result.message, ContainsSubstring("no project is open"));
    CHECK(history.undo_count() == 0);
}
