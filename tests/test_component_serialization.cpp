#include <aurore/scene/component_serialization.hpp>

#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/quaternion.hpp>

using namespace aurore::scene;
using aurore::ecs::Transform;

TEST_CASE("Transform to_json/from_json round-trip preserves values", "[scene]") {
    Transform original{};
    original.position = {1.5F, -2.0F, 3.25F};
    original.rotation = glm::angleAxis(glm::radians(45.0F), aurore::core::Vec3{0.0F, 1.0F, 0.0F});
    original.scale = {2.0F, 1.0F, 0.5F};

    nlohmann::json j;
    aurore::ecs::to_json(j, original);

    Transform round_tripped{};
    aurore::ecs::from_json(j, round_tripped);

    CHECK(round_tripped.position.x == original.position.x);
    CHECK(round_tripped.position.y == original.position.y);
    CHECK(round_tripped.position.z == original.position.z);
    CHECK(round_tripped.rotation.w == original.rotation.w);
    CHECK(round_tripped.rotation.x == original.rotation.x);
    CHECK(round_tripped.rotation.y == original.rotation.y);
    CHECK(round_tripped.rotation.z == original.rotation.z);
    CHECK(round_tripped.scale.x == original.scale.x);
    CHECK(round_tripped.scale.y == original.scale.y);
    CHECK(round_tripped.scale.z == original.scale.z);
}

TEST_CASE("component_registry contains exactly Transform (MeshRenderer deliberately excluded)",
          "[scene]") {
    const auto& registry = component_registry();
    REQUIRE(registry.size() == 1);
    CHECK(registry[0].name == "Transform");
}

TEST_CASE("component_registry's Transform save/load round-trips through a live Registry",
          "[scene]") {
    aurore::ecs::Registry registry;
    aurore::ecs::Entity e = registry.create();
    Transform t{};
    t.position = {7.0F, 8.0F, 9.0F};
    registry.emplace<Transform>(e, t);

    const auto& entry = component_registry()[0];
    const nlohmann::json saved = entry.save(registry, e);

    aurore::ecs::Entity e2 = registry.create();
    entry.load(registry, e2, saved);

    REQUIRE(registry.has<Transform>(e2));
    CHECK(registry.get<Transform>(e2).position.x == 7.0F);
    CHECK(registry.get<Transform>(e2).position.y == 8.0F);
    CHECK(registry.get<Transform>(e2).position.z == 9.0F);
}
