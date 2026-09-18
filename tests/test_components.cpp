#include <aurore/ecs/components.hpp>
#include <aurore/ecs/registry.hpp>

#include <catch2/catch_test_macros.hpp>

using namespace aurore::ecs;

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
    CHECK(mr.material == nullptr);
}

TEST_CASE("Registry can store Transform + MeshRenderer components together", "[ecs]") {
    Registry registry;
    Entity e = registry.create();

    const aurore::assets::AssetId mesh_id = aurore::assets::AssetId::generate();
    registry.emplace<Transform>(e, Transform{.position = {1.0F, 2.0F, 3.0F}});
    registry.emplace<MeshRenderer>(e, MeshRenderer{.mesh = mesh_id, .first_index = 0});

    CHECK(registry.has<Transform>(e));
    CHECK(registry.has<MeshRenderer>(e));
    CHECK(registry.get<Transform>(e).position.x == 1.0F);
    CHECK(registry.get<MeshRenderer>(e).mesh == mesh_id);
}
