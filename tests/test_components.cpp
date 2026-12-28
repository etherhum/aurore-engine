#include <aurore/ecs/registry.hpp>
#include <aurore/world/components.hpp>

#include <catch2/catch_test_macros.hpp>

using namespace aurore::ecs;
using namespace aurore::world;

TEST_CASE("Transform default values", "[ecs]") {
    Transform t{};
    CHECK(t.position.x == 0.0F);
    CHECK(t.position.y == 0.0F);
    CHECK(t.position.z == 0.0F);
    CHECK(t.scale.x == 1.0F);
    CHECK(t.scale.y == 1.0F);
    CHECK(t.scale.z == 1.0F);
    // Identity quaternion.
    CHECK(t.rotation.w == 1.0F);
    CHECK(t.rotation.x == 0.0F);
    CHECK(t.rotation.y == 0.0F);
    CHECK(t.rotation.z == 0.0F);
}

TEST_CASE("MeshRenderer default values and no RHI dependency needed to construct", "[ecs]") {
    MeshRenderer mr{};
    CHECK(mr.mesh.is_null());
    CHECK(mr.first_index == 0);
}

TEST_CASE("Registry can store Transform + MeshRenderer components together", "[ecs]") {
    Registry registry;
    Entity e = registry.create();

    const aurore::core::AssetId mesh_id = aurore::core::AssetId::generate();
    registry.emplace<Transform>(e, Transform{.position = {1.0F, 2.0F, 3.0F}});
    registry.emplace<MeshRenderer>(e, MeshRenderer{.mesh = mesh_id, .first_index = 0});

    CHECK(registry.has<Transform>(e));
    CHECK(registry.has<MeshRenderer>(e));
    CHECK(registry.get<Transform>(e).position.x == 1.0F);
    CHECK(registry.get<MeshRenderer>(e).mesh == mesh_id);
}

TEST_CASE("Light defaults are the lighting_demo sun, and a point light has its own defaults",
          "[ecs][light]") {
    const Light sun{};
    CHECK(sun.type == LightType::Directional);
    CHECK(sun.intensity > 0.0F);
    CHECK(sun.cast_shadows);
    CHECK(default_light(LightType::Directional).type == LightType::Directional);
    CHECK(default_light(LightType::Directional).color == sun.color);
    CHECK(default_light(LightType::Directional).intensity == sun.intensity);

    const Light point = default_light(LightType::Point);
    CHECK(point.type == LightType::Point);
    CHECK(point.range > 0.0F); // a point light with no range would light nothing
    CHECK(point.intensity > 0.0F);
    CHECK_FALSE(point.cast_shadows); // point-light shadows are out of scope

    const Light spot = default_light(LightType::Spot);
    CHECK(spot.type == LightType::Spot);
    CHECK(spot.color == std::array{1.0F, 1.0F, 1.0F});
    CHECK(spot.intensity > 0.0F);
    CHECK(spot.range == 10.0F);
    CHECK(spot.cast_shadows);
    CHECK(spot.inner_angle_degrees == 30.0F);
    CHECK(spot.outer_angle_degrees == 45.0F);
    CHECK(spot.fog_strength == 1.0F);
}

TEST_CASE("A Light lives beside a Transform on the same entity", "[ecs][light]") {
    Registry registry;
    const Entity e = registry.create();
    registry.emplace<Transform>(e, Transform{.position = {1.0F, 2.0F, 3.0F}});
    registry.emplace<Light>(e, default_light(LightType::Point));
    CHECK(registry.has<Light>(e));
    CHECK(registry.get<Light>(e).type == LightType::Point);
}
