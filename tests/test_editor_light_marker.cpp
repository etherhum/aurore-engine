#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/world_transform.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <numbers>
#include <vector>

#include "../editor/builtin_assets.hpp"
#include "../editor/light_marker.hpp"
#include "../editor/scene_assets.hpp"
#include "fake_rhi.hpp"

using aurore::assets::MeshAsset;
using aurore::core::Mat4;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::editor::append_light_marker_draws;
using aurore::editor::directional_marker_geometry;
using aurore::editor::DrawMaterial;
using aurore::editor::light_marker_model;
using aurore::editor::MarkerGeometry;
using aurore::editor::point_marker_geometry;
using aurore::editor::SceneAssets;
using aurore::editor::spot_marker_geometry;
using aurore::rhi::BufferHandle;
using aurore::scene_io::Scene;
using aurore::scene_renderer::Draw;
using aurore::world::Light;
using aurore::world::LightType;
using aurore::world::Transform;
using Catch::Approx;

namespace {

constexpr float kHalfPi = std::numbers::pi_v<float> / 2.0F;

Vec3 position(const MarkerGeometry& geometry, std::uint32_t index) {
    const auto& p = geometry.positions[index];
    return {p[0], p[1], p[2]};
}

Vec3 normal(const MarkerGeometry& geometry, std::uint32_t index) {
    const auto& n = geometry.attributes[index].normal;
    return {n[0], n[1], n[2]};
}

// Every marker triangle must have area, face the way its own vertex normals point (so winding is
// counter-clockwise from outside and back-face culling shows the outside), and stay in range.
void check_closed_outward_geometry(const MarkerGeometry& geometry) {
    REQUIRE(!geometry.indices.empty());
    REQUIRE(geometry.indices.size() % 3 == 0);
    REQUIRE(geometry.positions.size() == geometry.attributes.size());
    for (std::size_t i = 0; i < geometry.indices.size(); i += 3) {
        const std::uint32_t a = geometry.indices[i];
        const std::uint32_t b = geometry.indices[i + 1];
        const std::uint32_t c = geometry.indices[i + 2];
        REQUIRE(a < geometry.positions.size());
        REQUIRE(b < geometry.positions.size());
        REQUIRE(c < geometry.positions.size());
        const Vec3 face = glm::cross(position(geometry, b) - position(geometry, a),
                                     position(geometry, c) - position(geometry, a));
        CHECK(glm::length(face) > 1.0e-7F);
        const Vec3 expected = normal(geometry, a) + normal(geometry, b) + normal(geometry, c);
        CHECK(glm::dot(face, expected) > 0.0F);
    }
}

void check_bounds_contain_vertices(const MarkerGeometry& geometry) {
    REQUIRE(geometry.bounds.valid);
    for (std::uint32_t i = 0; i < geometry.positions.size(); ++i) {
        const Vec3 p = position(geometry, i);
        CHECK(std::isfinite(p.x));
        CHECK(std::isfinite(p.y));
        CHECK(std::isfinite(p.z));
        CHECK(p.x >= geometry.bounds.min.x);
        CHECK(p.y >= geometry.bounds.min.y);
        CHECK(p.z >= geometry.bounds.min.z);
        CHECK(p.x <= geometry.bounds.max.x);
        CHECK(p.y <= geometry.bounds.max.y);
        CHECK(p.z <= geometry.bounds.max.z);
    }
}

constexpr BufferHandle kPointPositions{.id = 21};
constexpr BufferHandle kPointAttributes{.id = 22};
constexpr BufferHandle kPointIndices{.id = 23};
constexpr BufferHandle kArrowPositions{.id = 31};
constexpr BufferHandle kArrowAttributes{.id = 32};
constexpr BufferHandle kArrowIndices{.id = 33};
constexpr BufferHandle kConePositions{.id = 41};
constexpr BufferHandle kConeAttributes{.id = 42};
constexpr BufferHandle kConeIndices{.id = 43};
constexpr DrawMaterial kMaterial{.material_index = 5, .bindless_texture_index = 9};

struct World {
    aurore::test::NullDevice device;
    aurore::assets::AssetDatabase assets_db;
    aurore::residency::ResidencyManager assets_gpu{device, assets_db,
                                                   aurore::core::jobs::engine_pool()};
    SceneAssets assets{assets_db, assets_gpu};
    Scene scene;
    std::vector<Draw> draws;

    void register_markers() {
        assets.register_builtin_mesh(aurore::editor::builtin_point_marker_id(),
                                     MeshAsset{.vertex_buffer = kPointPositions,
                                               .index_buffer = kPointIndices,
                                               .index_count = 11,
                                               .attribute_buffer = kPointAttributes});
        assets.register_builtin_mesh(aurore::editor::builtin_directional_marker_id(),
                                     MeshAsset{.vertex_buffer = kArrowPositions,
                                               .index_buffer = kArrowIndices,
                                               .index_count = 13,
                                               .attribute_buffer = kArrowAttributes});
        assets.register_builtin_mesh(aurore::editor::builtin_spot_marker_id(),
                                     MeshAsset{.vertex_buffer = kConePositions,
                                               .index_buffer = kConeIndices,
                                               .index_count = 17,
                                               .attribute_buffer = kConeAttributes});
    }
    Entity add_light(const Light& light, const Transform& transform = {}) {
        const Entity entity = scene.registry().create();
        scene.registry().emplace<Transform>(entity, transform);
        scene.registry().emplace<Light>(entity, light);
        return entity;
    }
    void collect(const Vec3& camera = {0.0F, 0.0F, 10.0F}) {
        aurore::world::propagate_world_transforms(scene.registry());
        draws.clear();
        append_light_marker_draws(scene.registry(), assets, camera, kMaterial, draws);
    }
};

} // namespace

TEST_CASE("The point marker is a closed outward sphere of diameter 1", "[editor][markers]") {
    const MarkerGeometry& sphere = point_marker_geometry();
    check_closed_outward_geometry(sphere);
    check_bounds_contain_vertices(sphere);
    for (std::uint32_t i = 0; i < sphere.positions.size(); ++i) {
        CHECK(glm::length(position(sphere, i)) == Approx(0.5F));
    }
    CHECK(sphere.bounds.min.y == Approx(-0.5F));
    CHECK(sphere.bounds.max.y == Approx(0.5F));
}

TEST_CASE("The directional marker is an outward arrow of length 1 along -Z", "[editor][markers]") {
    const MarkerGeometry& arrow = directional_marker_geometry();
    check_closed_outward_geometry(arrow);
    check_bounds_contain_vertices(arrow);
    CHECK(arrow.bounds.max.z == Approx(0.0F).margin(1.0e-6F)); // the tail is at the origin
    CHECK(arrow.bounds.min.z == Approx(-1.0F));                // the tip
    // The tip is a single point on the axis.
    bool tip_found = false;
    for (std::uint32_t i = 0; i < arrow.positions.size(); ++i) {
        const Vec3 p = position(arrow, i);
        if (p.z < -0.999F) {
            tip_found = true;
            CHECK(p.x == Approx(0.0F).margin(1.0e-6F));
            CHECK(p.y == Approx(0.0F).margin(1.0e-6F));
        }
    }
    CHECK(tip_found);
}

TEST_CASE("The spot marker is an outward cone that opens along -Z from its tip",
          "[editor][markers]") {
    const MarkerGeometry& cone = spot_marker_geometry();
    check_closed_outward_geometry(cone);
    check_bounds_contain_vertices(cone);
    CHECK(cone.bounds.max.z == Approx(0.0F).margin(1.0e-6F));
    CHECK(cone.bounds.min.z < -0.5F);
    CHECK(cone.bounds.min.z >= -1.0F);
    for (std::uint32_t i = 0; i < cone.positions.size(); ++i) {
        const Vec3 p = position(cone, i);
        // As wide as it is far from the tip.
        CHECK(glm::length(glm::vec2(p)) <= -p.z);
    }
}

TEST_CASE("A marker is placed at the light and scales with its distance from the camera",
          "[editor][markers]") {
    const Mat4 world = glm::translate(Mat4{1.0F}, Vec3{1.0F, 2.0F, 3.0F});
    const Mat4 near_model = light_marker_model(LightType::Point, world, Vec3{1.0F, 2.0F, 13.0F});
    const Mat4 far_model = light_marker_model(LightType::Point, world, Vec3{1.0F, 2.0F, 23.0F});

    CHECK(near_model[3][0] == Approx(1.0F));
    CHECK(near_model[3][1] == Approx(2.0F));
    CHECK(near_model[3][2] == Approx(3.0F));
    CHECK(near_model[0][0] == Approx(10.0F * aurore::editor::kMarkerSizePerMeter));
    CHECK(far_model[0][0] == Approx(20.0F * aurore::editor::kMarkerSizePerMeter));
    CHECK(far_model[0][0] == Approx(2.0F * near_model[0][0]));
}

TEST_CASE("A camera on top of a light never collapses its marker", "[editor][markers]") {
    const Mat4 world = glm::translate(Mat4{1.0F}, Vec3{4.0F, 0.0F, 0.0F});
    const Mat4 model = light_marker_model(LightType::Point, world, Vec3{4.0F, 0.0F, 0.0F});
    CHECK(model[0][0] == Approx(aurore::editor::kMinMarkerScale));
}

TEST_CASE("A directional or spot marker's -Z follows the light's, ignoring scale and mirroring",
          "[editor][markers]") {
    const LightType type = GENERATE(LightType::Directional, LightType::Spot);
    // A light turned a quarter turn about +Y points along -X; a big mirrored scale must neither
    // change the arrow's direction nor mirror (flip the winding of) the marker.
    const Mat4 rotation = glm::mat4_cast(glm::angleAxis(kHalfPi, Vec3{0.0F, 1.0F, 0.0F}));
    const Mat4 world = glm::translate(Mat4{1.0F}, Vec3{0.0F, 3.0F, 0.0F}) * rotation *
                       glm::scale(Mat4{1.0F}, Vec3{-4.0F, 4.0F, 4.0F});
    const Mat4 model = light_marker_model(type, world, Vec3{0.0F, 3.0F, 10.0F});

    const Vec3 tip = Vec3(model * glm::vec4(0.0F, 0.0F, -1.0F, 1.0F));
    const Vec3 origin = Vec3(model * glm::vec4(0.0F, 0.0F, 0.0F, 1.0F));
    const Vec3 direction = glm::normalize(tip - origin);
    CHECK(direction.x == Approx(-1.0F).margin(1.0e-5F));
    CHECK(direction.y == Approx(0.0F).margin(1.0e-5F));
    CHECK(direction.z == Approx(0.0F).margin(1.0e-5F));
    CHECK(glm::determinant(glm::mat3(model)) > 0.0F);
}

TEST_CASE("A directional marker stays well defined for a light pointing straight down or up",
          "[editor][markers]") {
    for (const float angle : {-kHalfPi, kHalfPi}) {
        const Mat4 world = glm::mat4_cast(glm::angleAxis(angle, Vec3{1.0F, 0.0F, 0.0F}));
        const Mat4 model =
            light_marker_model(LightType::Directional, world, Vec3{0.0F, 0.0F, 10.0F});
        const Vec3 tip = Vec3(model * glm::vec4(0.0F, 0.0F, -1.0F, 1.0F));
        const Vec3 origin = Vec3(model * glm::vec4(0.0F, 0.0F, 0.0F, 1.0F));
        const Vec3 direction = glm::normalize(tip - origin);
        // -Z rotated by `angle` about +X: (0, sin(angle), -cos(angle)) with cos ~ 0.
        CHECK(direction.y == Approx(std::sin(angle)).margin(1.0e-5F));
        CHECK(std::isfinite(model[0][0]));
        CHECK(glm::determinant(glm::mat3(model)) > 0.0F);
    }
}

TEST_CASE("Every light entity gets one unlit, shadowless draw carrying its id",
          "[editor][markers]") {
    World world;
    world.register_markers();
    Light point = aurore::world::default_light(LightType::Point);
    point.color = {0.5F, 1.5F, 0.0F}; // above 1 and below the floor
    const Entity sun = world.add_light(aurore::world::default_light(LightType::Directional));
    const Entity lamp = world.add_light(point, Transform{.position = {2.0F, 0.0F, 0.0F}});
    const Entity spot = world.add_light(aurore::world::default_light(LightType::Spot));
    // An entity without a Light has no marker.
    const Entity plain = world.scene.registry().create();
    world.scene.registry().emplace<Transform>(plain);

    world.collect();

    REQUIRE(world.draws.size() == 3);
    const Draw* spot_draw = nullptr;
    const Draw* sun_draw = nullptr;
    const Draw* lamp_draw = nullptr;
    for (const Draw& draw : world.draws) {
        if (draw.entity_index == sun.index) {
            sun_draw = &draw;
        } else if (draw.entity_index == lamp.index) {
            lamp_draw = &draw;
        } else if (draw.entity_index == spot.index) {
            spot_draw = &draw;
        }
    }
    REQUIRE(sun_draw != nullptr);
    REQUIRE(lamp_draw != nullptr);
    REQUIRE(spot_draw != nullptr);
    CHECK(spot_draw->entity_generation == spot.generation);
    CHECK(spot_draw->position_buffer == kConePositions);
    CHECK(spot_draw->attribute_buffer == kConeAttributes);
    CHECK(spot_draw->index_buffer == kConeIndices);
    CHECK(spot_draw->index_count == 17);

    CHECK(sun_draw->entity_generation == sun.generation);
    CHECK(sun_draw->position_buffer == kArrowPositions);
    CHECK(sun_draw->attribute_buffer == kArrowAttributes);
    CHECK(sun_draw->index_buffer == kArrowIndices);
    CHECK(sun_draw->index_count == 13);
    CHECK(lamp_draw->position_buffer == kPointPositions);
    CHECK(lamp_draw->index_buffer == kPointIndices);
    CHECK(lamp_draw->index_count == 11);
    CHECK(lamp_draw->model[3][0] == Approx(2.0F));

    for (const Draw* draw : {sun_draw, lamp_draw, spot_draw}) {
        CHECK((draw->flags & aurore::scene_renderer::kInstanceFlagUnlit) != 0U);
        CHECK_FALSE(draw->casts_shadow);
        CHECK(draw->first_index == 0);
        CHECK(draw->material_index == 5);
        CHECK(draw->bindless_texture_index == 9);
    }
    // Albedo is the light's color kept inside [floor, 1]: a black channel would hide the marker.
    CHECK(lamp_draw->color[0] == Approx(0.5F));
    CHECK(lamp_draw->color[1] == Approx(1.0F));
    CHECK(lamp_draw->color[2] == Approx(aurore::editor::kMinMarkerChannel));
    CHECK(lamp_draw->color[3] == Approx(1.0F));
}

TEST_CASE("The marker of a turned sun points along its turned light, at its own place",
          "[editor][markers]") {
    World world;
    world.register_markers();
    const Entity sun = world.add_light(aurore::world::default_light(LightType::Directional),
                                       Transform{.position = {1.0F, 2.0F, 3.0F}});
    aurore::world::propagate_world_transforms(world.scene.registry());
    const auto down = glm::angleAxis(glm::radians(-90.0F), Vec3{1.0F, 0.0F, 0.0F});
    append_light_marker_draws(world.scene.registry(), world.assets, Vec3{0.0F, 0.0F, 10.0F},
                              kMaterial, world.draws,
                              aurore::editor::TurnedSun{.entity = sun, .rotation = down});
    REQUIRE(world.draws.size() == 1);
    const auto& model = world.draws[0].model;
    CHECK(Vec3(model[3]) == Vec3{1.0F, 2.0F, 3.0F});
    CHECK(glm::length(glm::normalize(-Vec3(model[2])) - Vec3{0.0F, -1.0F, 0.0F}) < 1.0e-5F);
}

TEST_CASE("append_light_marker_draws adds to the list and skips what it cannot draw",
          "[editor][markers]") {
    World world;
    world.add_light(aurore::world::default_light(LightType::Point));

    // Marker meshes not registered: nothing is drawn and nothing fails.
    world.collect();
    CHECK(world.draws.empty());

    world.register_markers();
    // A light created after the last propagation has no world transform: skipped.
    aurore::world::propagate_world_transforms(world.scene.registry());
    world.add_light(aurore::world::default_light(LightType::Point));
    Draw existing;
    existing.entity_index = 77;
    world.draws = {existing};
    append_light_marker_draws(world.scene.registry(), world.assets, Vec3{0.0F, 0.0F, 10.0F},
                              kMaterial, world.draws);

    REQUIRE(world.draws.size() == 2); // the existing draw is kept, one marker appended
    CHECK(world.draws[0].entity_index == 77);
}

TEST_CASE("A light with a non-finite transform draws no marker", "[editor][markers]") {
    World world;
    world.register_markers();
    world.add_light(aurore::world::default_light(LightType::Point),
                    Transform{.position = {std::numeric_limits<float>::infinity(), 0.0F, 0.0F}});
    const Entity fine = world.add_light(aurore::world::default_light(LightType::Point));

    world.collect();

    REQUIRE(world.draws.size() == 1);
    CHECK(world.draws[0].entity_index == fine.index);
}
