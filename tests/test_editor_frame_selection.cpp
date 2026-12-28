#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/world_transform.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <vector>

#include "../editor/frame_selection.hpp"
#include "../editor/scene_assets.hpp"
#include "fake_rhi.hpp"

using aurore::assets::MeshAsset;
using aurore::core::AssetId;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::editor::frame_entity;
using aurore::editor::FrameCamera;
using aurore::editor::kFrameFallbackRadius;
using aurore::editor::kFrameMargin;
using aurore::editor::SceneAssets;
using aurore::scene_io::Scene;
using aurore::world::MeshRenderer;
using aurore::world::Transform;
using aurore::world::WorldTransform;
using Catch::Approx;

namespace {

constexpr float kVerticalFov = glm::pi<float>() / 3.0F; // 60 degrees: sin(half-angle) == 0.5

FrameCamera make_camera(float aspect = 1.0F) {
    return FrameCamera{.vertical_fov_radians = kVerticalFov,
                       .aspect = aspect,
                       .min_distance = 0.5F,
                       .max_distance = 1000.0F};
}

// The distance the contract prescribes for a sphere of `radius`, recomputed here from
// the documented formula rather than read back from the implementation.
float expected_distance(float radius, float aspect) {
    const float horizontal = 2.0F * std::atan(std::tan(kVerticalFov / 2.0F) * aspect);
    return radius / std::sin(std::min(kVerticalFov, horizontal) / 2.0F) * kFrameMargin;
}

// A real SceneAssets (over a no-op device) and Scene; entities reference a unit cube with
// valid +-0.5 bounds, or other procedural meshes registered by the test.
struct World {
    aurore::test::NullDevice device;
    aurore::assets::AssetDatabase assets_db;
    aurore::residency::ResidencyManager assets_gpu{device, assets_db,
                                                   aurore::core::jobs::engine_pool()};
    SceneAssets assets{assets_db, assets_gpu};
    Scene scene;
    AssetId cube = assets.register_procedural_mesh(MeshAsset{
        .vertex_buffer = {},
        .index_buffer = {},
        .index_count = 0,
        .bounds = {.min = {-0.5F, -0.5F, -0.5F}, .max = {0.5F, 0.5F, 0.5F}, .valid = true},
    });

    Entity make_entity(const Transform& transform) {
        const Entity entity = scene.registry().create();
        scene.registry().emplace<Transform>(entity, transform);
        return entity;
    }
    Entity make_cube(const Transform& transform) {
        const Entity entity = make_entity(transform);
        scene.registry().emplace<MeshRenderer>(entity, MeshRenderer{.mesh = cube});
        return entity;
    }
    void propagate() {
        aurore::world::propagate_world_transforms(scene.registry());
    }
    [[nodiscard]] auto frame(Entity entity, const FrameCamera& cam = make_camera()) const {
        return frame_entity(scene.registry(), assets, entity, cam);
    }
};

} // namespace

TEST_CASE("frame_entity fits a unit cube at its world position", "[editor][frame]") {
    World world;
    const Entity cube = world.make_cube(Transform{.position = {10.0F, -2.0F, 3.0F}});
    world.propagate();

    const auto fit = world.frame(cube);

    REQUIRE(fit.has_value());
    CHECK(fit->target.x == Approx(10.0F));
    CHECK(fit->target.y == Approx(-2.0F));
    CHECK(fit->target.z == Approx(3.0F));
    CHECK(fit->distance == Approx(expected_distance(std::sqrt(3.0F) / 2.0F, 1.0F)));
}

TEST_CASE("frame_entity covers rotated, non-uniform and reflected transforms", "[editor][frame]") {
    World world;

    SECTION("a non-uniform scale rotated a quarter turn extends along the other axis") {
        // 4x1x1 about Z by 90 degrees: world half-extents (0.5, 2, 0.5).
        const Entity cube = world.make_cube(
            Transform{.rotation = glm::angleAxis(glm::half_pi<float>(), Vec3{0.0F, 0.0F, 1.0F}),
                      .scale = {4.0F, 1.0F, 1.0F}});
        world.propagate();

        const auto fit = world.frame(cube);

        REQUIRE(fit.has_value());
        CHECK(fit->target.x == Approx(0.0F).margin(1e-5F));
        CHECK(fit->target.y == Approx(0.0F).margin(1e-5F));
        CHECK(fit->distance == Approx(expected_distance(0.5F * std::sqrt(18.0F), 1.0F)));
    }

    SECTION("a reflected scale keeps the box ordered and centred") {
        const Entity cube = world.make_cube(
            Transform{.position = {5.0F, 0.0F, 0.0F}, .scale = {-2.0F, 1.0F, 1.0F}});
        world.propagate();

        const auto fit = world.frame(cube);

        REQUIRE(fit.has_value());
        CHECK(fit->target.x == Approx(5.0F));
        CHECK(fit->distance == Approx(expected_distance(0.5F * std::sqrt(6.0F), 1.0F)));
    }

    SECTION("an arbitrary rotation is bounded by its eight corners, not its axes") {
        // Rotating a unit cube 45 degrees about Z widens its world box to sqrt(2) in x and y.
        const Entity cube = world.make_cube(Transform{
            .rotation = glm::angleAxis(glm::quarter_pi<float>(), Vec3{0.0F, 0.0F, 1.0F})});
        world.propagate();

        const auto fit = world.frame(cube);

        REQUIRE(fit.has_value());
        CHECK(fit->distance ==
              Approx(expected_distance(0.5F * std::sqrt(2.0F + 2.0F + 1.0F), 1.0F)));
    }
}

TEST_CASE("frame_entity frames the subtree, through the parent transform", "[editor][frame]") {
    World world;
    const Entity parent =
        world.make_entity(Transform{.position = {0.0F, 10.0F, 0.0F}, .scale = {2.0F, 2.0F, 2.0F}});
    const Entity left = world.make_cube(Transform{.position = {-1.5F, 0.0F, 0.0F}});
    const Entity right = world.make_cube(Transform{.position = {1.5F, 0.0F, 0.0F}});
    world.scene.set_parent(left, parent);
    world.scene.set_parent(right, parent);
    world.propagate();

    SECTION("an empty parent frames the union of its children") {
        const auto fit = world.frame(parent);

        // Children sit at world x = +-3 with world size 1 * 2: union x in [-4, 4], y and z +-1.
        REQUIRE(fit.has_value());
        CHECK(fit->target.x == Approx(0.0F).margin(1e-5F));
        CHECK(fit->target.y == Approx(10.0F));
        CHECK(fit->distance ==
              Approx(expected_distance(0.5F * std::sqrt(64.0F + 4.0F + 4.0F), 1.0F)));
    }

    SECTION("a child frames only itself") {
        const auto fit = world.frame(right);

        REQUIRE(fit.has_value());
        CHECK(fit->target.x == Approx(3.0F));
        CHECK(fit->target.y == Approx(10.0F));
        CHECK(fit->distance == Approx(expected_distance(0.5F * std::sqrt(12.0F), 1.0F)));
    }
}

TEST_CASE("frame_entity distance is decided by the narrower field of view", "[editor][frame]") {
    World world;
    const Entity cube = world.make_cube(Transform{});
    world.propagate();
    const float radius = std::sqrt(3.0F) / 2.0F;

    const auto tall = world.frame(cube, make_camera(0.5F));
    const auto wide = world.frame(cube, make_camera(2.0F));

    REQUIRE(tall.has_value());
    REQUIRE(wide.has_value());
    CHECK(tall->distance == Approx(expected_distance(radius, 0.5F)));
    CHECK(wide->distance == Approx(expected_distance(radius, 2.0F)));
    CHECK(tall->distance > wide->distance);
    // A wide viewport is limited by the vertical field of view, exactly as a square one.
    CHECK(wide->distance == Approx(expected_distance(radius, 1.0F)));
}

TEST_CASE("frame_entity without usable bounds centres on the world position", "[editor][frame]") {
    World world;
    const AssetId unmeasured = world.assets.register_procedural_mesh(MeshAsset{});
    const Entity empty = world.make_entity(Transform{.position = {1.0F, 2.0F, 3.0F}});
    const Entity unmeasured_mesh = world.make_entity(Transform{.position = {4.0F, 5.0F, 6.0F}});
    world.scene.registry().emplace<MeshRenderer>(unmeasured_mesh, MeshRenderer{.mesh = unmeasured});
    const Entity stale_asset = world.make_entity(Transform{.position = {7.0F, 8.0F, 9.0F}});
    world.scene.registry().emplace<MeshRenderer>(stale_asset,
                                                 MeshRenderer{.mesh = AssetId::generate()});
    world.propagate();

    for (const auto& [entity, expected] : {std::pair{empty, Vec3{1.0F, 2.0F, 3.0F}},
                                           std::pair{unmeasured_mesh, Vec3{4.0F, 5.0F, 6.0F}},
                                           std::pair{stale_asset, Vec3{7.0F, 8.0F, 9.0F}}}) {
        const auto fit = world.frame(entity);
        REQUIRE(fit.has_value());
        CHECK(fit->target.x == Approx(expected.x));
        CHECK(fit->target.y == Approx(expected.y));
        CHECK(fit->target.z == Approx(expected.z));
        CHECK(fit->distance == Approx(expected_distance(kFrameFallbackRadius, 1.0F)));
    }
}

TEST_CASE("frame_entity fits the sub-mesh the entity draws, not the whole asset",
          "[editor][frame][submesh]") {
    World world;
    // Two sub-meshes far apart; the asset's own bounds (the union) must not be used.
    const AssetId model = world.assets.register_procedural_mesh(MeshAsset{
        .vertex_buffer = {},
        .index_buffer = {},
        .index_count = 9,
        .bounds = {.min = {0.0F, 0.0F, 0.0F}, .max = {12.0F, 2.0F, 2.0F}, .valid = true},
        .sub_meshes = {
            aurore::assets::SubMesh{
                .first_index = 0,
                .index_count = 3,
                .bounds = {.min = {0.0F, 0.0F, 0.0F}, .max = {2.0F, 2.0F, 2.0F}, .valid = true}},
            aurore::assets::SubMesh{
                .first_index = 3,
                .index_count = 6,
                .bounds = {.min = {10.0F, 0.0F, 0.0F}, .max = {12.0F, 2.0F, 2.0F}, .valid = true}},
        }});
    const Entity second = world.make_entity(Transform{});
    world.scene.registry().emplace<MeshRenderer>(second,
                                                 MeshRenderer{.mesh = model, .first_index = 3});
    const Entity unselected = world.make_entity(Transform{.position = {4.0F, 5.0F, 6.0F}});
    world.scene.registry().emplace<MeshRenderer>(unselected,
                                                 MeshRenderer{.mesh = model, .first_index = 1});
    world.propagate();

    const auto fit = world.frame(second);
    REQUIRE(fit.has_value());
    CHECK(fit->target.x == Approx(11.0F));
    CHECK(fit->target.y == Approx(1.0F));
    CHECK(fit->target.z == Approx(1.0F));
    CHECK(fit->distance == Approx(expected_distance(std::sqrt(3.0F), 1.0F)));

    // A first_index that starts no sub-mesh is not drawn, so framing falls back to the world
    // position like an unmeasured mesh.
    const auto fallback = world.frame(unselected);
    REQUIRE(fallback.has_value());
    CHECK(fallback->target.x == Approx(4.0F));
    CHECK(fallback->target.y == Approx(5.0F));
    CHECK(fallback->target.z == Approx(6.0F));
    CHECK(fallback->distance == Approx(expected_distance(kFrameFallbackRadius, 1.0F)));
}

TEST_CASE("frame_entity clamps to the orbit limits", "[editor][frame]") {
    World world;
    const Entity huge = world.make_cube(Transform{.scale = {5000.0F, 5000.0F, 5000.0F}});
    const Entity tiny = world.make_cube(Transform{.scale = {0.001F, 0.001F, 0.001F}});
    world.propagate();
    FrameCamera cam = make_camera();
    cam.min_distance = 0.5F;
    cam.max_distance = 50.0F;

    const auto far = world.frame(huge, cam);
    const auto near = world.frame(tiny, cam);

    REQUIRE(far.has_value());
    REQUIRE(near.has_value());
    CHECK(far->distance == 50.0F);
    CHECK(near->distance == 0.5F);
}

TEST_CASE("frame_entity is a no-op for an invalid selection or unusable input", "[editor][frame]") {
    World world;
    const Entity cube = world.make_cube(Transform{});

    SECTION("an entity that has not been propagated yet has no world position") {
        CHECK_FALSE(world.frame(cube).has_value());
    }

    world.propagate();

    SECTION("the null entity") {
        CHECK_FALSE(world.frame(aurore::ecs::kNullEntity).has_value());
    }
    SECTION("a destroyed entity, even after its slot is reused") {
        world.scene.registry().destroy(cube);
        const Entity replacement = world.make_cube(Transform{.position = {9.0F, 9.0F, 9.0F}});
        world.propagate();
        REQUIRE(replacement.index == cube.index);

        CHECK_FALSE(world.frame(cube).has_value());
        CHECK(world.frame(replacement).has_value());
    }
    SECTION("camera facts that cannot produce a distance") {
        FrameCamera bad = make_camera();
        bad.aspect = 0.0F;
        CHECK_FALSE(world.frame(cube, bad).has_value());
        bad = make_camera();
        bad.min_distance = 10.0F;
        bad.max_distance = 1.0F;
        CHECK_FALSE(world.frame(cube, bad).has_value());
        bad = make_camera();
        bad.vertical_fov_radians = std::numeric_limits<float>::quiet_NaN();
        CHECK_FALSE(world.frame(cube, bad).has_value());
    }
    SECTION("a non-finite transform never yields a camera") {
        world.scene.registry().get<Transform>(cube).position.x =
            std::numeric_limits<float>::quiet_NaN();
        world.propagate();
        CHECK_FALSE(world.frame(cube).has_value());
    }
}

TEST_CASE("a group is framed whole", "[editor][frame]") {
    World world;
    const Entity left = world.make_cube(Transform{.position = {-4.5F, 0.0F, 0.0F}});
    const Entity right = world.make_cube(Transform{.position = {4.5F, 0.0F, 0.0F}});
    const Entity empty = world.make_entity(Transform{.position = {0.0F, 20.0F, 0.0F}});
    world.propagate();
    const auto frame = [&](std::vector<Entity> entities) {
        return aurore::editor::frame_entities(world.scene.registry(), world.assets, entities,
                                              make_camera());
    };

    const auto fit = frame({left, right});
    REQUIRE(fit.has_value());
    CHECK(fit->target.x == Approx(0.0F).margin(1.0e-5F));
    CHECK(fit->distance == Approx(expected_distance(0.5F * std::sqrt(102.0F), 1.0F)));
    // An entity without a mesh counts with its fallback sphere: y from -0.5 to 21.
    const auto with_empty = frame({left, right, empty});
    REQUIRE(with_empty.has_value());
    CHECK(with_empty->target.y == Approx(10.25F));

    // One alone, and one beside a stale handle, are framed as before.
    const Entity gone = world.make_cube({});
    world.scene.registry().destroy(gone);
    const auto alone = world.frame(left);
    const auto beside = frame({left, gone});
    REQUIRE((alone.has_value() && beside.has_value()));
    CHECK(beside->target == alone->target);
    CHECK(beside->distance == alone->distance);
    CHECK_FALSE(frame({gone}).has_value());
    CHECK_FALSE(frame({}).has_value());
}

TEST_CASE("the box of a selected entity follows its mesh", "[editor][frame]") {
    World world;
    const Entity root = world.make_entity(Transform{.position = {1.0F, 0.0F, 0.0F}});
    const Entity cube = world.make_cube(
        Transform{.rotation = glm::angleAxis(glm::radians(45.0F), glm::vec3(0.0F, 1.0F, 0.0F))});
    world.scene.set_parent(cube, root);
    const Entity empty = world.make_entity(Transform{.position = {0.0F, 3.0F, 0.0F}});
    const Entity bare = world.scene.registry().create();
    world.propagate();
    const auto box = [&](Entity entity) {
        return aurore::editor::selection_box(world.scene.registry(), world.assets, entity);
    };

    const auto turned = box(cube);
    REQUIRE(turned.has_value());
    // Turned with the cube: its sides keep their length of 1.
    for (const std::size_t side : {1U, 2U, 4U}) {
        CHECK(glm::length((*turned)[side] - (*turned)[0]) == Approx(1.0F));
    }
    const auto around = box(root); // the box around its child, along the axes
    REQUIRE(around.has_value());
    CHECK((*around)[1].x - (*around)[0].x == Approx(std::sqrt(2.0F)));
    const auto point = box(empty);
    REQUIRE(point.has_value());
    CHECK((*point)[7].y == Approx(3.0F + aurore::editor::kPointBoxHalfSize));
    CHECK_FALSE(box(bare).has_value());
}

TEST_CASE("frame_entity terminates on a parent cycle", "[editor][frame]") {
    // KI-0016: drag-drop can currently build a parent cycle; framing must not loop.
    World world;
    const Entity a = world.make_cube(Transform{});
    const Entity b = world.make_cube(Transform{.position = {4.0F, 0.0F, 0.0F}});
    world.scene.set_parent(b, a);
    world.scene.set_parent(a, b);
    world.scene.registry().emplace<WorldTransform>(
        a, WorldTransform{.matrix = aurore::core::Mat4{1.0F}});
    world.scene.registry().emplace<WorldTransform>(
        b,
        WorldTransform{.matrix = glm::translate(aurore::core::Mat4{1.0F}, Vec3{4.0F, 0.0F, 0.0F})});

    const auto fit = world.frame(a);

    REQUIRE(fit.has_value());
    CHECK(fit->target.x == Approx(2.0F));
    CHECK(fit->distance == Approx(expected_distance(0.5F * std::sqrt(25.0F + 1.0F + 1.0F), 1.0F)));
}

TEST_CASE("A point light is framed by its range and a directional light by the fallback radius",
          "[editor][frame]") {
    World world;
    aurore::world::Light point = aurore::world::default_light(aurore::world::LightType::Point);
    point.range = 6.0F;
    const Entity lamp = world.make_entity(Transform{.position = {4.0F, 5.0F, 6.0F}});
    world.scene.registry().emplace<aurore::world::Light>(lamp, point);
    const Entity sun = world.make_entity(Transform{.position = {-1.0F, 2.0F, 0.0F}});
    world.scene.registry().emplace<aurore::world::Light>(
        sun, aurore::world::default_light(aurore::world::LightType::Directional));
    world.propagate();

    const auto lamp_fit = world.frame(lamp);
    REQUIRE(lamp_fit.has_value());
    CHECK(lamp_fit->target.x == Approx(4.0F));
    CHECK(lamp_fit->target.y == Approx(5.0F));
    CHECK(lamp_fit->target.z == Approx(6.0F));
    CHECK(lamp_fit->distance == Approx(expected_distance(6.0F, 1.0F)));

    const auto sun_fit = world.frame(sun);
    REQUIRE(sun_fit.has_value());
    CHECK(sun_fit->target.x == Approx(-1.0F));
    CHECK(sun_fit->distance == Approx(expected_distance(kFrameFallbackRadius, 1.0F)));
}

TEST_CASE("A spot is framed by its cone", "[editor][frame]") {
    World world;
    aurore::world::Light spot = aurore::world::default_light(aurore::world::LightType::Spot);
    spot.range = 8.0F;
    spot.outer_angle_degrees = 120.0F;
    // It shines along -Z, so the circle of the cone is at half its range.
    const Entity lamp = world.make_entity(Transform{.position = {1.0F, 2.0F, 3.0F}});
    world.scene.registry().emplace<aurore::world::Light>(lamp, spot);
    world.propagate();

    const auto fit = world.frame(lamp);
    REQUIRE(fit.has_value());
    CHECK(fit->target.x == Approx(1.0F));
    CHECK(fit->target.y == Approx(2.0F));
    CHECK(fit->target.z == Approx(-1.0F));
    CHECK(fit->distance == Approx(expected_distance(4.0F * std::sqrt(3.0F), 1.0F)));
}

TEST_CASE("A light with an unusable range keeps the fallback radius and a mesh still wins",
          "[editor][frame]") {
    World world;
    aurore::world::Light bad = aurore::world::default_light(aurore::world::LightType::Point);
    bad.range = std::numeric_limits<float>::quiet_NaN();
    const Entity lamp = world.make_entity(Transform{});
    world.scene.registry().emplace<aurore::world::Light>(lamp, bad);

    // A light entity that also draws a mesh is framed by the mesh bounds, not its range.
    aurore::world::Light wide = aurore::world::default_light(aurore::world::LightType::Point);
    wide.range = 50.0F;
    const Entity lit_cube = world.make_cube(Transform{});
    world.scene.registry().emplace<aurore::world::Light>(lit_cube, wide);
    world.propagate();

    const auto lamp_fit = world.frame(lamp);
    REQUIRE(lamp_fit.has_value());
    CHECK(lamp_fit->distance == Approx(expected_distance(kFrameFallbackRadius, 1.0F)));

    const auto cube_fit = world.frame(lit_cube);
    REQUIRE(cube_fit.has_value());
    CHECK(cube_fit->distance == Approx(expected_distance(std::sqrt(3.0F) / 2.0F, 1.0F)));
}

TEST_CASE("fit_sphere frames a sphere by the narrower field of view", "[editor][frame]") {
    const Vec3 center{1.0F, 2.0F, 3.0F};

    SECTION("a square aspect uses the vertical field of view") {
        // sin(30 degrees) == 0.5, so distance = radius / 0.5 * margin.
        const auto fit = aurore::editor::fit_sphere(center, 2.0F, make_camera(1.0F));

        REQUIRE(fit.has_value());
        CHECK(fit->target == center);
        CHECK(fit->distance == Approx(2.0F / 0.5F * kFrameMargin));
    }

    SECTION("a wide viewport is limited by the vertical field of view") {
        const auto fit = aurore::editor::fit_sphere(center, 2.0F, make_camera(2.0F));

        REQUIRE(fit.has_value());
        CHECK(fit->distance == Approx(expected_distance(2.0F, 1.0F)));
    }

    SECTION("a tall viewport is limited by the horizontal field of view") {
        const auto fit = aurore::editor::fit_sphere(center, 2.0F, make_camera(0.5F));

        REQUIRE(fit.has_value());
        CHECK(fit->distance == Approx(expected_distance(2.0F, 0.5F)));
        CHECK(fit->distance > expected_distance(2.0F, 1.0F));
    }
}

TEST_CASE("fit_sphere clamps the distance to the orbit limits", "[editor][frame]") {
    const Vec3 center{};

    const auto close_fit = aurore::editor::fit_sphere(center, 0.01F, make_camera());
    REQUIRE(close_fit.has_value());
    CHECK(close_fit->distance == Approx(0.5F));

    const auto distant_fit = aurore::editor::fit_sphere(center, 1.0e6F, make_camera());
    REQUIRE(distant_fit.has_value());
    CHECK(distant_fit->distance == Approx(1000.0F));

    const auto point = aurore::editor::fit_sphere(center, 0.0F, make_camera());
    REQUIRE(point.has_value());
    CHECK(point->distance == Approx(0.5F));
}

TEST_CASE("fit_sphere rejects unusable inputs", "[editor][frame]") {
    constexpr float kNan = std::numeric_limits<float>::quiet_NaN();
    constexpr float kInf = std::numeric_limits<float>::infinity();
    const Vec3 center{};

    CHECK_FALSE(aurore::editor::fit_sphere(center, -1.0F, make_camera()).has_value());
    CHECK_FALSE(aurore::editor::fit_sphere(center, kNan, make_camera()).has_value());
    CHECK_FALSE(aurore::editor::fit_sphere(center, kInf, make_camera()).has_value());
    CHECK_FALSE(aurore::editor::fit_sphere({kNan, 0.0F, 0.0F}, 1.0F, make_camera()).has_value());
    CHECK_FALSE(aurore::editor::fit_sphere({0.0F, kInf, 0.0F}, 1.0F, make_camera()).has_value());

    FrameCamera bad = make_camera();
    bad.aspect = 0.0F;
    CHECK_FALSE(aurore::editor::fit_sphere(center, 1.0F, bad).has_value());
    bad = make_camera();
    bad.vertical_fov_radians = kNan;
    CHECK_FALSE(aurore::editor::fit_sphere(center, 1.0F, bad).has_value());
    bad = make_camera();
    bad.min_distance = 2000.0F; // above max_distance
    CHECK_FALSE(aurore::editor::fit_sphere(center, 1.0F, bad).has_value());
}

TEST_CASE("frame_entity equals fit_sphere of the entity's box", "[editor][frame]") {
    World world;
    const Entity cube = world.make_cube(Transform{.position = {4.0F, 5.0F, -6.0F}});
    world.propagate();

    const FrameCamera camera = make_camera(1.5F);
    const auto framed = world.frame(cube, camera);
    const auto fitted =
        aurore::editor::fit_sphere({4.0F, 5.0F, -6.0F}, std::sqrt(3.0F) / 2.0F, camera);

    REQUIRE(framed.has_value());
    REQUIRE(fitted.has_value());
    CHECK(framed->target.x == Approx(fitted->target.x));
    CHECK(framed->target.y == Approx(fitted->target.y));
    CHECK(framed->target.z == Approx(fitted->target.z));
    CHECK(framed->distance == Approx(fitted->distance));
}

// 0037:T003d (ADR-0036 section 5): the orbit camera reaches about 1 km; the scroll zoom keeps its
// 0.5 m notches up close and moves 10 % of the distance per notch beyond 5 m.
TEST_CASE("the orbit zoom is linear up close and proportional far away", "[editor][view_range]") {
    using aurore::editor::orbit_zoom;
    CHECK(orbit_zoom(3.0F, 1.0F) == Approx(2.5F));
    CHECK(orbit_zoom(3.0F, -2.0F) == Approx(4.0F));
    CHECK(orbit_zoom(5.0F, 1.0F) == Approx(4.5F));
    CHECK(orbit_zoom(100.0F, 1.0F) == Approx(90.0F));
    CHECK(orbit_zoom(100.0F, -1.0F) == Approx(110.0F));
    CHECK(orbit_zoom(990.0F, -1.0F) == aurore::editor::kOrbitMaxDistance);
    CHECK(orbit_zoom(0.6F, 1.0F) == aurore::editor::kOrbitMinDistance);
    CHECK(orbit_zoom(42.0F, std::numeric_limits<float>::quiet_NaN()) == 42.0F);
    CHECK(orbit_zoom(std::numeric_limits<float>::infinity(), 0.0F) ==
          aurore::editor::kOrbitMinDistance);
    // From the old 50 m cap to 1 km takes a few dozen notches.
    float distance = 50.0F;
    int notches = 0;
    while (distance < aurore::editor::kOrbitMaxDistance && notches < 100) {
        distance = orbit_zoom(distance, -1.0F);
        ++notches;
    }
    CHECK(notches < 40);
    CHECK(aurore::editor::kEditorFarPlane > aurore::editor::kOrbitMaxDistance * 2.0F);
}
