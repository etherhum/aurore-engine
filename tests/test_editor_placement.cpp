#include <aurore/assets/asset_metadata.hpp>
#include <aurore/assets/material_asset.hpp>
#include <aurore/core/camera.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/world_transform.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <string>

#include "../editor/asset_import.hpp"
#include "../editor/asset_payload.hpp"
#include "../editor/demo_color.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/material_authoring.hpp"
#include "../editor/placement.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/viewport_pick.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::AssetKind;
using aurore::assets::MaterialAsset;
using aurore::core::AssetId;
using aurore::core::Mat4;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Name;
using aurore::editor::assign_dropped_material;
using aurore::editor::cursor_ray;
using aurore::editor::DemoColor;
using aurore::editor::drop_material;
using aurore::editor::drop_point;
using aurore::editor::EditHistory;
using aurore::editor::kPlacementGroundRange;
using aurore::editor::place_cataloged_mesh;
using aurore::editor::SceneAssets;
using aurore::editor::SelectionState;
using aurore::editor::viewport_accepts_asset;
using aurore::editor::viewport_drop_point;
using aurore::editor::ViewportImageRegion;
using aurore::editor::ViewportPoint;
using aurore::editor::ViewportTexel;
using aurore::test::CountingDevice;
using aurore::test::TempDir;
using aurore::world::MaterialRef;
using aurore::world::MeshRenderer;
using aurore::world::Transform;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace {

// A 400 x 300 item at (100, 50) showing an 800 x 600 render (the extent cancels in the mapping).
const ViewportImageRegion kImage{.min = {.x = 100.0F, .y = 50.0F},
                                 .max = {.x = 500.0F, .y = 350.0F},
                                 .width = 800,
                                 .height = 600,
                                 .visible = true};
constexpr float kAspect = 4.0F / 3.0F;
constexpr float kHalfPi = 1.57079632679F;

Mat4 projection() {
    return aurore::core::perspective(kHalfPi, kAspect, 0.1F, 100.0F);
}
Mat4 look(const Vec3& eye, const Vec3& target) {
    return aurore::core::look_at(eye, target, Vec3{0.0F, 1.0F, 0.0F});
}
void check_vec(const Vec3& actual, const Vec3& expected, float margin = 1e-4F) {
    CHECK(actual.x == Approx(expected.x).margin(margin));
    CHECK(actual.y == Approx(expected.y).margin(margin));
    CHECK(actual.z == Approx(expected.z).margin(margin));
}

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();

} // namespace

TEST_CASE("The cursor ray passes through the image centre and the corners with the Y flip",
          "[editor][placement]") {
    const Mat4 view = look({0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F});

    const auto centre = cursor_ray(kImage, {.x = 300.0F, .y = 200.0F}, view, projection());
    REQUIRE(centre.has_value());
    check_vec(centre->origin, {0.0F, 0.0F, 0.0F});
    check_vec(centre->direction, {0.0F, 0.0F, -1.0F});

    // Top-left pixel: NDC (-1, -1). The Vulkan-flipped projection puts the top of the image
    // up in the world (+y) and the left of it on -x; fov 90 and aspect 4/3 give the slopes.
    const auto top_left = cursor_ray(kImage, kImage.min, view, projection());
    REQUIRE(top_left.has_value());
    check_vec(top_left->direction, glm::normalize(Vec3{-kAspect, 1.0F, -1.0F}));

    const ViewportPoint inside_bottom_right{.x = std::nextafter(500.0F, 0.0F),
                                            .y = std::nextafter(350.0F, 0.0F)};
    const auto bottom_right = cursor_ray(kImage, inside_bottom_right, view, projection());
    REQUIRE(bottom_right.has_value());
    check_vec(bottom_right->direction, glm::normalize(Vec3{kAspect, -1.0F, -1.0F}), 1e-3F);

    // Only the vertical position decides the slope in y, only the horizontal one in x.
    const auto top_centre = cursor_ray(kImage, {.x = 300.0F, .y = 50.0F}, view, projection());
    REQUIRE(top_centre.has_value());
    check_vec(top_centre->direction, glm::normalize(Vec3{0.0F, 1.0F, -1.0F}));
}

TEST_CASE("The cursor ray starts at the eye of any camera", "[editor][placement]") {
    const Mat4 view = look({3.0F, 4.0F, 5.0F}, {3.0F, 4.0F, 0.0F});
    const auto ray = cursor_ray(kImage, {.x = 300.0F, .y = 200.0F}, view, projection());
    REQUIRE(ray.has_value());
    check_vec(ray->origin, {3.0F, 4.0F, 5.0F});
    check_vec(ray->direction, {0.0F, 0.0F, -1.0F});

    const Mat4 turned = look({0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}); // looking along +x
    const auto sideways = cursor_ray(kImage, {.x = 300.0F, .y = 200.0F}, turned, projection());
    REQUIRE(sideways.has_value());
    check_vec(sideways->direction, {1.0F, 0.0F, 0.0F});
}

TEST_CASE("No ray exists outside the half-open image, for an unavailable image or a bad matrix",
          "[editor][placement]") {
    const Mat4 view = look({0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F});
    const ViewportPoint inside{.x = 300.0F, .y = 200.0F};

    CHECK_FALSE(cursor_ray(kImage, kImage.max, view, projection()).has_value());
    CHECK_FALSE(cursor_ray(kImage, {.x = 99.0F, .y = 200.0F}, view, projection()).has_value());
    CHECK_FALSE(cursor_ray(kImage, {.x = 300.0F, .y = 350.0F}, view, projection()).has_value());
    CHECK_FALSE(cursor_ray(kImage, {.x = kNaN, .y = 200.0F}, view, projection()).has_value());
    CHECK_FALSE(cursor_ray(ViewportImageRegion{}, inside, view, projection()).has_value());

    ViewportImageRegion hidden = kImage;
    hidden.visible = false;
    CHECK_FALSE(cursor_ray(hidden, inside, view, projection()).has_value());

    Mat4 nan_view = view;
    nan_view[3][0] = kNaN;
    CHECK_FALSE(cursor_ray(kImage, inside, nan_view, projection()).has_value());
    Mat4 inf_projection = projection();
    inf_projection[0][0] = kInf;
    CHECK_FALSE(cursor_ray(kImage, inside, view, inf_projection).has_value());
    CHECK_FALSE(cursor_ray(kImage, inside, view, Mat4(0.0F)).has_value());
    CHECK_FALSE(cursor_ray(kImage, inside, Mat4(0.0F), projection()).has_value());
}

TEST_CASE("The drop point is the ground hit within range, else the orbit-distance point",
          "[editor][placement]") {
    SECTION("a ray straight down hits the plane under the eye") {
        const auto drop = drop_point({{0.0F, 5.0F, 0.0F}, {0.0F, -1.0F, 0.0F}}, 10.0F);
        REQUIRE(drop.has_value());
        CHECK(drop->on_ground);
        check_vec(drop->position, {0.0F, 0.0F, 0.0F});
    }
    SECTION("an oblique ray lands on y = 0 exactly") {
        const Vec3 direction = glm::normalize(Vec3{1.0F, -1.0F, 0.0F});
        const auto drop = drop_point({{0.0F, 2.0F, 0.0F}, direction}, 10.0F);
        REQUIRE(drop.has_value());
        CHECK(drop->on_ground);
        CHECK(drop->position.y == 0.0F);
        CHECK(drop->position.x == Approx(2.0F));
    }
    SECTION("a camera below the plane looking up still hits it in front of the eye") {
        const auto drop = drop_point({{0.0F, -3.0F, 0.0F}, {0.0F, 1.0F, 0.0F}}, 10.0F);
        REQUIRE(drop.has_value());
        CHECK(drop->on_ground);
        check_vec(drop->position, {0.0F, 0.0F, 0.0F});
    }
    SECTION("a ray going up from above the plane falls back to the orbit distance") {
        const Vec3 direction = glm::normalize(Vec3{0.0F, 1.0F, -1.0F});
        const auto drop = drop_point({{0.0F, 2.0F, 0.0F}, direction}, 8.0F);
        REQUIRE(drop.has_value());
        CHECK_FALSE(drop->on_ground);
        check_vec(drop->position, direction * 8.0F + Vec3{0.0F, 2.0F, 0.0F});
    }
    SECTION("a ray parallel to the plane or starting on it falls back") {
        const auto parallel = drop_point({{0.0F, 2.0F, 0.0F}, {0.0F, 0.0F, -1.0F}}, 7.0F);
        REQUIRE(parallel.has_value());
        CHECK_FALSE(parallel->on_ground);
        check_vec(parallel->position, {0.0F, 2.0F, -7.0F});

        const auto on_plane = drop_point({{0.0F, 0.0F, 0.0F}, {0.0F, -1.0F, 0.0F}}, 7.0F);
        REQUIRE(on_plane.has_value());
        CHECK_FALSE(on_plane->on_ground);
        check_vec(on_plane->position, {0.0F, -7.0F, 0.0F});
    }
    SECTION("the plane counts up to exactly the range and not beyond it") {
        // origin y 25 and slope 0.25 meet the plane at t = 100 exactly (binary-exact values).
        const Vec3 direction{0.96824584F, -0.25F, 0.0F};
        const auto at_range = drop_point({{0.0F, 25.0F, 0.0F}, direction}, 5.0F);
        REQUIRE(at_range.has_value());
        CHECK(kPlacementGroundRange == 100.0F);
        CHECK(at_range->on_ground);

        const auto beyond = drop_point({{0.0F, 25.5F, 0.0F}, direction}, 5.0F);
        REQUIRE(beyond.has_value());
        CHECK_FALSE(beyond->on_ground);
        check_vec(beyond->position, Vec3{0.0F, 25.5F, 0.0F} + direction * 5.0F);
    }
    SECTION("an unusable orbit distance matters only when the fallback is needed") {
        const auto ground = drop_point({{0.0F, 5.0F, 0.0F}, {0.0F, -1.0F, 0.0F}}, kNaN);
        CHECK(ground.has_value());
        const aurore::editor::CursorRay up{{0.0F, 2.0F, 0.0F}, {0.0F, 1.0F, 0.0F}};
        CHECK_FALSE(drop_point(up, kNaN).has_value());
        CHECK_FALSE(drop_point(up, 0.0F).has_value());
        CHECK_FALSE(drop_point(up, -1.0F).has_value());
        CHECK_FALSE(drop_point(up, kInf).has_value());
    }
    SECTION("a non-finite ray places nothing") {
        CHECK_FALSE(drop_point({{kNaN, 5.0F, 0.0F}, {0.0F, -1.0F, 0.0F}}, 5.0F).has_value());
        CHECK_FALSE(drop_point({{0.0F, 5.0F, 0.0F}, {0.0F, kInf, 0.0F}}, 5.0F).has_value());
    }
}

TEST_CASE("A viewport drop is placed through the real camera maths", "[editor][placement]") {
    SECTION("the centre looks at the ground point under the target") {
        const Mat4 view = look({0.0F, 5.0F, 5.0F}, {0.0F, 0.0F, 0.0F});
        const auto drop =
            viewport_drop_point(kImage, {.x = 300.0F, .y = 200.0F}, view, projection(), 7.0F);
        REQUIRE(drop.has_value());
        CHECK(drop->on_ground);
        check_vec(drop->position, {0.0F, 0.0F, 0.0F}, 1e-3F);
    }
    SECTION("right is +x and lower in the image is nearer the camera") {
        const Mat4 view = look({0.0F, 5.0F, 5.0F}, {0.0F, 0.0F, 0.0F});
        const auto right =
            viewport_drop_point(kImage, {.x = 400.0F, .y = 200.0F}, view, projection(), 7.0F);
        const auto below =
            viewport_drop_point(kImage, {.x = 300.0F, .y = 300.0F}, view, projection(), 7.0F);
        REQUIRE(right.has_value());
        REQUIRE(below.has_value());
        CHECK(right->position.x > 0.5F);
        CHECK(right->position.z == Approx(0.0F).margin(0.5F));
        CHECK(below->position.z > 0.5F);
        CHECK(below->position.x == Approx(0.0F).margin(1e-3F));
    }
    SECTION("a horizontal view drops at the orbit distance in front of the eye") {
        const Mat4 view = look({0.0F, 2.0F, 0.0F}, {0.0F, 2.0F, -10.0F});
        const auto drop =
            viewport_drop_point(kImage, {.x = 300.0F, .y = 200.0F}, view, projection(), 7.0F);
        REQUIRE(drop.has_value());
        CHECK_FALSE(drop->on_ground);
        check_vec(drop->position, {0.0F, 2.0F, -7.0F}, 1e-3F);
    }
    SECTION("outside the image there is no drop") {
        const Mat4 view = look({0.0F, 5.0F, 5.0F}, {0.0F, 0.0F, 0.0F});
        CHECK_FALSE(viewport_drop_point(kImage, {.x = 10.0F, .y = 10.0F}, view, projection(), 7.0F)
                        .has_value());
    }
}

TEST_CASE("The viewport accepts meshes, materials and environments but not textures",
          "[editor][placement]") {
    CHECK(viewport_accepts_asset(AssetKind::Mesh));
    CHECK(viewport_accepts_asset(AssetKind::Material));
    CHECK(viewport_accepts_asset(AssetKind::Environment));
    CHECK_FALSE(viewport_accepts_asset(AssetKind::Texture));
}

namespace {

// A temporary project whose models are cataloged but not resident in the session's manager,
// like a project the editor has just opened.
struct Session {
    TempDir dir{"aurore_placement_"};
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    aurore::scene_io::Scene scene;
    SelectionState selection;
    EditHistory history;
    aurore::editor::AssetMaterialApplier applier{manager};

    Session() {
        aurore::test::write_project(dir.root, "Placement");
        history.set_material_applier(&applier);
        manager.database.open_project(aurore::assets::load_project(dir.root).value());
    }
    [[nodiscard]] std::filesystem::path assets() const {
        return dir.root / "Assets";
    }
    void reopen() {
        manager.database.open_project(aurore::assets::load_project(dir.root).value());
    }
    // Copies the glTF fixture into the project, mints its sidecar through a separate manager
    // (so nothing is resident here) and rescans.
    AssetId catalog_model(const std::string& fixture) {
        const std::filesystem::path target = assets() / "Models" / fixture;
        std::filesystem::create_directories(target.parent_path());
        std::filesystem::copy_file(std::filesystem::path(AURORE_GLTF_FIXTURES_DIR) / fixture,
                                   target);
        CountingDevice importer_device;
        aurore::assets::AssetDatabase importer_db;
        aurore::residency::ResidencyManager importer_gpu{importer_device, importer_db,
                                                         aurore::core::jobs::engine_pool()};
        SceneAssets importer{importer_db, importer_gpu};
        importer.database.open_project(aurore::assets::load_project(dir.root).value());
        const AssetId id = importer.import_project_mesh(target).id;
        reopen();
        return id;
    }
    AssetId add_material(const std::string& relative) {
        const std::filesystem::path target = assets() / relative;
        std::filesystem::create_directories(target.parent_path());
        aurore::assets::write_material_file(target, MaterialAsset{});
        const AssetId id = AssetId::generate();
        aurore::test::write_sidecar(target, id, AssetKind::Material);
        reopen();
        return id;
    }
    [[nodiscard]] aurore::ecs::Registry& registry() {
        return scene.registry();
    }
    [[nodiscard]] std::size_t entity_count() {
        std::size_t count = 0;
        for (auto [entity, transform] : aurore::ecs::View<Transform>(registry())) {
            static_cast<void>(entity);
            static_cast<void>(transform);
            ++count;
        }
        return count;
    }
    [[nodiscard]] Entity find_named(const std::string& name) {
        for (auto [entity, component] : aurore::ecs::View<Name>(registry())) {
            if (component.value == name) {
                return entity;
            }
        }
        return kNullEntity;
    }
    [[nodiscard]] Entity add_mesh_entity() {
        const Entity entity = registry().create();
        registry().emplace<MeshRenderer>(entity, MeshRenderer{});
        return entity;
    }
};

} // namespace

TEST_CASE("A cataloged mesh is placed at the drop point as one selected, undoable root",
          "[editor][placement]") {
    Session s;
    const AssetId id = s.catalog_model("nested_nodes.gltf");
    REQUIRE(s.manager.find(id) == nullptr); // cataloged, not resident

    // Something else is selected: the parent is still the scene root.
    const Entity other = s.registry().create();
    s.registry().emplace<Transform>(other, Transform{});
    s.selection.select(s.registry(), other);

    const auto result =
        place_cataloged_mesh(s.manager, s.scene, s.selection, s.history, id, {10.0F, 0.0F, -4.0F});

    REQUIRE(result.ok);
    CHECK_THAT(result.message, ContainsSubstring("nested_nodes.gltf"));
    CHECK(s.manager.find(id) != nullptr); // resolved first, resident like any scene asset
    const Entity root = s.find_named("Root");
    REQUIRE(root != kNullEntity);
    CHECK(result.root == root);
    CHECK(result.id == id);
    CHECK(s.selection.selected(s.registry()) == root);
    CHECK_FALSE(s.registry().has<aurore::world::Parent>(root));
    CHECK(s.entity_count() == 5); // `other` plus Root, Arm, Hand, Mirror

    // The root's translation is the drop point (not added to the model's own (1, 2, 3)); the
    // children keep their local transforms.
    check_vec(s.registry().get<Transform>(root).position, {10.0F, 0.0F, -4.0F});
    check_vec(s.registry().get<Transform>(s.find_named("Hand")).position, {5.0F, 6.0F, 7.0F});
    const auto& arm = s.registry().get<Transform>(s.find_named("Arm"));
    CHECK(arm.scale.x == Approx(2.0F));

    // Components of the imported model: MeshRenderer and DemoColor, no MaterialRef.
    const Entity hand = s.find_named("Hand");
    CHECK(s.registry().get<MeshRenderer>(hand).mesh == id);
    CHECK(s.registry().has<DemoColor>(hand));
    CHECK_FALSE(s.registry().has<MaterialRef>(hand));

    // The new subtree has no WorldTransform until the next propagation; that then composes.
    CHECK_FALSE(s.registry().has<aurore::world::WorldTransform>(root));
    aurore::world::propagate_world_transforms(s.registry());
    REQUIRE(s.registry().has<aurore::world::WorldTransform>(root));
    CHECK(s.registry().get<aurore::world::WorldTransform>(root).matrix[3][0] == Approx(10.0F));
    CHECK(s.registry().get<aurore::world::WorldTransform>(root).matrix[3][2] == Approx(-4.0F));

    SECTION("one undo removes the whole subtree and restores the selection, redo brings it back") {
        REQUIRE(s.history.undo_count() == 1);
        REQUIRE(s.history.undo(s.scene, s.selection));
        CHECK(s.entity_count() == 1);
        CHECK(s.find_named("Root") == kNullEntity);
        REQUIRE(s.history.redo(s.scene, s.selection));
        CHECK(s.entity_count() == 5);
        check_vec(s.registry().get<Transform>(s.find_named("Root")).position, {10.0F, 0.0F, -4.0F});
    }
    SECTION("placing it again reuses the resident asset and adds one more step") {
        const std::size_t buffers = s.device.buffers_created();
        const auto again = place_cataloged_mesh(s.manager, s.scene, s.selection, s.history, id,
                                                {0.0F, 0.0F, 0.0F});
        REQUIRE(again.ok);
        CHECK(s.device.buffers_created() == buffers);
        CHECK(s.history.undo_count() == 2);
        CHECK(s.entity_count() == 9);
    }
}

TEST_CASE("The placed root keeps the model's own rotation and scale", "[editor][placement]") {
    Session s;
    // The fixture's only node carries a reflecting matrix and the translation (1, 2, 3): a
    // decomposed non-identity rotation and a negative scale, all of which must survive but
    // the translation.
    const AssetId id = s.catalog_model("matrix_reflection.gltf");

    const auto result =
        place_cataloged_mesh(s.manager, s.scene, s.selection, s.history, id, {7.0F, 0.0F, -2.0F});

    REQUIRE(result.ok);
    const auto* nodes = s.manager.find_nodes(id);
    REQUIRE(nodes != nullptr);
    REQUIRE(nodes->size() == 1);
    const aurore::assets::ModelNode& node = nodes->front();
    const Transform& placed = s.registry().get<Transform>(result.root);
    check_vec(placed.position, {7.0F, 0.0F, -2.0F});
    check_vec(placed.scale, node.scale);
    CHECK(placed.scale.x * placed.scale.y * placed.scale.z < 0.0F); // the reflection is kept
    CHECK(placed.rotation.w == Approx(node.rotation.w).margin(1e-5));
    CHECK(placed.rotation.x == Approx(node.rotation.x).margin(1e-5));
    CHECK(placed.rotation.y == Approx(node.rotation.y).margin(1e-5));
    CHECK(placed.rotation.z == Approx(node.rotation.z).margin(1e-5));
    // Not the model's own translation (1, 2, 3).
    CHECK(node.translation.x == Approx(1.0F));
    CHECK(placed.position.x != Approx(node.translation.x));
}

TEST_CASE("A single-root and a multi-root model take the drop point on their root",
          "[editor][placement]") {
    Session s;
    const AssetId triangle = s.catalog_model("triangle.glb");
    const AssetId pair = s.catalog_model("instanced.gltf");

    const auto single = place_cataloged_mesh(s.manager, s.scene, s.selection, s.history, triangle,
                                             {1.0F, 2.0F, 3.0F});
    REQUIRE(single.ok);
    check_vec(s.registry().get<Transform>(s.find_named("Tri")).position, {1.0F, 2.0F, 3.0F});
    CHECK(s.registry().get<MeshRenderer>(s.find_named("Tri")).mesh == triangle);

    const auto group =
        place_cataloged_mesh(s.manager, s.scene, s.selection, s.history, pair, {-6.0F, 0.0F, 2.0F});
    REQUIRE(group.ok);
    const Entity root = s.find_named("instanced");
    REQUIRE(root != kNullEntity);
    CHECK(group.root == root);
    check_vec(s.registry().get<Transform>(root).position, {-6.0F, 0.0F, 2.0F});
    CHECK_FALSE(s.registry().has<MeshRenderer>(root)); // the identity group root
}

TEST_CASE("A mesh that cannot be placed changes nothing and says why", "[editor][placement]") {
    Session s;
    const AssetId model = s.catalog_model("triangle.glb");
    const AssetId material = s.add_material("Materials/m.material.json");
    const Entity keep = s.add_mesh_entity();
    s.selection.select(s.registry(), keep);
    const std::size_t entities = s.entity_count();
    const std::size_t buffers = s.device.buffers_created();

    const auto expect_nothing_placed = [&](const aurore::editor::ImportResult& result) {
        CHECK_FALSE(result.ok);
        CHECK(result.root == kNullEntity);
        CHECK_FALSE(result.message.empty());
        CHECK_THAT(result.message, ContainsSubstring("Not placed"));
        CHECK(s.entity_count() == entities);
        CHECK(s.selection.selected(s.registry()) == keep);
        CHECK(s.history.undo_count() == 0);
        CHECK_FALSE(s.history.can_redo());
        CHECK(s.device.buffers_created() == buffers);
    };

    SECTION("an id that is not in the catalog") {
        expect_nothing_placed(place_cataloged_mesh(s.manager, s.scene, s.selection, s.history,
                                                   AssetId::generate(), {0.0F, 0.0F, 0.0F}));
    }
    SECTION("a material is not a mesh") {
        expect_nothing_placed(place_cataloged_mesh(s.manager, s.scene, s.selection, s.history,
                                                   material, {0.0F, 0.0F, 0.0F}));
    }
    SECTION("a source file that is gone") {
        std::filesystem::remove(s.assets() / "Models" / "triangle.glb");
        expect_nothing_placed(place_cataloged_mesh(s.manager, s.scene, s.selection, s.history,
                                                   model, {0.0F, 0.0F, 0.0F}));
    }
    SECTION("a source file that no longer imports") {
        std::ofstream broken(s.assets() / "Models" / "triangle.glb",
                             std::ios::binary | std::ios::trunc);
        broken << "not a glb";
        broken.close();
        expect_nothing_placed(place_cataloged_mesh(s.manager, s.scene, s.selection, s.history,
                                                   model, {0.0F, 0.0F, 0.0F}));
        CHECK(s.manager.find(model) == nullptr);
    }
    SECTION("a drop position that is not finite") {
        expect_nothing_placed(place_cataloged_mesh(s.manager, s.scene, s.selection, s.history,
                                                   model, {kNaN, 0.0F, 0.0F}));
        expect_nothing_placed(place_cataloged_mesh(s.manager, s.scene, s.selection, s.history,
                                                   model, {0.0F, kInf, 0.0F}));
    }
}

TEST_CASE("A material drop assigns to the entity under the texel as one undo step",
          "[editor][placement]") {
    Session s;
    const AssetId rock = s.add_material("Materials/rock.material.json");
    const Entity target = s.add_mesh_entity();

    const auto result = assign_dropped_material(s.manager, s.registry(), s.history, target, rock);

    REQUIRE(result.ok);
    CHECK(s.registry().get<MaterialRef>(target).material == rock);
    REQUIRE(s.history.undo_count() == 1);
    REQUIRE(s.history.undo(s.scene, s.selection));
    CHECK_FALSE(s.registry().has<MaterialRef>(target));
    REQUIRE(s.history.redo(s.scene, s.selection));
    CHECK(s.registry().get<MaterialRef>(target).material == rock);
}

TEST_CASE("A material drop that has no valid entity under it assigns nothing",
          "[editor][placement]") {
    Session s;
    const AssetId rock = s.add_material("Materials/rock.material.json");
    const Entity target = s.add_mesh_entity();

    const auto expect_refused = [&](std::optional<Entity> under, const char* cause) {
        const auto result =
            assign_dropped_material(s.manager, s.registry(), s.history, under, rock);
        CHECK_FALSE(result.ok);
        CHECK_THAT(result.message, ContainsSubstring(cause));
        CHECK_FALSE(s.registry().has<MaterialRef>(target));
        CHECK(s.history.undo_count() == 0);
        CHECK(s.manager.find_material(rock) == nullptr); // not even made resident
    };

    SECTION("an unavailable readback") {
        expect_refused(std::nullopt, "not available");
    }
    SECTION("background") {
        expect_refused(kNullEntity, "drop it on an entity");
    }
    SECTION("a stale handle") {
        const Entity gone = s.registry().create();
        s.registry().destroy(gone);
        expect_refused(gone, "no longer exists");
    }
    SECTION("an entity without a mesh") {
        const Entity bare = s.registry().create();
        const auto result = assign_dropped_material(s.manager, s.registry(), s.history, bare, rock);
        CHECK_FALSE(result.ok);
        CHECK_THAT(result.message, ContainsSubstring("no mesh"));
        CHECK_FALSE(s.registry().has<MaterialRef>(bare));
        CHECK(s.history.undo_count() == 0);
    }
    SECTION("a material that cannot be loaded leaves the entity as it was") {
        std::filesystem::remove(s.assets() / "Materials" / "rock.material.json");
        const auto result =
            assign_dropped_material(s.manager, s.registry(), s.history, target, rock);
        CHECK_FALSE(result.ok);
        CHECK_FALSE(s.registry().has<MaterialRef>(target));
        CHECK(s.history.undo_count() == 0);
    }
}

TEST_CASE("The material drop reads the pixel with the current scene epoch", "[editor][placement]") {
    Session s;
    const AssetId rock = s.add_material("Materials/rock.material.json");
    const Entity target = s.add_mesh_entity();

    // A frame submitted for the scene epoch it was rendered in, like ViewportPanel::read_pixel.
    const std::uint64_t rendered_epoch = s.selection.scene_epoch();
    std::optional<ViewportTexel> asked;
    const auto read = [&](std::uint32_t x, std::uint32_t y,
                          std::uint64_t scene_epoch) -> std::optional<Entity> {
        asked = ViewportTexel{.x = x, .y = y};
        if (scene_epoch != rendered_epoch) {
            return std::nullopt;
        }
        return target;
    };

    SECTION("the same scene assigns, at the texel the drop gave") {
        const auto result = drop_material(s.manager, s.registry(), s.history, s.selection,
                                          {.x = 12, .y = 34}, rock, read);
        REQUIRE(result.ok);
        REQUIRE(asked.has_value());
        CHECK(asked->x == 12);
        CHECK(asked->y == 34);
        CHECK(s.registry().get<MaterialRef>(target).material == rock);
    }
    SECTION("a replaced scene makes the old frame unavailable and nothing is assigned") {
        s.selection.scene_replaced();
        const auto result = drop_material(s.manager, s.registry(), s.history, s.selection,
                                          {.x = 12, .y = 34}, rock, read);
        CHECK_FALSE(result.ok);
        CHECK_FALSE(s.registry().has<MaterialRef>(target));
        CHECK(s.history.undo_count() == 0);
    }
}
