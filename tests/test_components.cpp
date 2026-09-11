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
    CHECK(mr.vertex_buffer_id == 0);
    CHECK(mr.index_buffer_id == 0);
    CHECK(mr.index_count == 0);
    CHECK(mr.first_index == 0);
    CHECK(mr.material == nullptr);
}

TEST_CASE("Registry can store Transform + MeshRenderer components together", "[ecs]") {
    Registry registry;
    Entity e = registry.create();

    registry.emplace<Transform>(e, Transform{.position = {1.0F, 2.0F, 3.0F}});
    registry.emplace<MeshRenderer>(
        e, MeshRenderer{
               .vertex_buffer_id = 10, .index_buffer_id = 20, .index_count = 36, .first_index = 0});

    CHECK(registry.has<Transform>(e));
    CHECK(registry.has<MeshRenderer>(e));
    CHECK(registry.get<Transform>(e).position.x == 1.0F);
    CHECK(registry.get<MeshRenderer>(e).vertex_buffer_id == 10);
    CHECK(registry.get<MeshRenderer>(e).index_count == 36);
}
