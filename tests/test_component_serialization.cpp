#include <aurore/assets/asset_id.hpp>
#include <aurore/scene/component_serialization.hpp>

#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/quaternion.hpp>

using namespace aurore::scene;
using aurore::ecs::MeshRenderer;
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

// spec 0014-asset-pipeline-foundation T008 - closes M11/M13's
// previously-documented gap: MeshRenderer now IS serializable.
TEST_CASE("MeshRenderer to_json/from_json round-trip preserves mesh/first_index, not material",
          "[scene]") {
    MeshRenderer original{};
    original.mesh = aurore::assets::AssetId::generate();
    original.first_index = 12;
    original.material = reinterpret_cast<aurore::materials::MaterialInstance*>(0x1234);

    nlohmann::json j;
    aurore::ecs::to_json(j, original);

    MeshRenderer round_tripped{};
    aurore::ecs::from_json(j, round_tripped);

    CHECK(round_tripped.mesh == original.mesh);
    CHECK(round_tripped.first_index == original.first_index);
    // material is never serialized (spec.md's non-goal) - always
    // nullptr after a load, regardless of what was saved.
    CHECK(round_tripped.material == nullptr);
}

TEST_CASE("component_registry contains Transform and MeshRenderer", "[scene]") {
    const auto& registry = component_registry();
    REQUIRE(registry.size() == 2);
    CHECK(registry[0].name == "Transform");
    CHECK(registry[1].name == "MeshRenderer");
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

TEST_CASE("component_registry's MeshRenderer save/load round-trips through a live Registry",
          "[scene]") {
    aurore::ecs::Registry registry;
    aurore::ecs::Entity e = registry.create();
    MeshRenderer mr{};
    mr.mesh = aurore::assets::AssetId::generate();
    mr.first_index = 6;
    registry.emplace<MeshRenderer>(e, mr);

    const auto& entry = component_registry()[1];
    const nlohmann::json saved = entry.save(registry, e);

    aurore::ecs::Entity e2 = registry.create();
    entry.load(registry, e2, saved);

    REQUIRE(registry.has<MeshRenderer>(e2));
    CHECK(registry.get<MeshRenderer>(e2).mesh == mr.mesh);
    CHECK(registry.get<MeshRenderer>(e2).first_index == 6);
}
