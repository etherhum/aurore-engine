#include <aurore/ecs/view.hpp>
#include <aurore/scene/component_serialization.hpp>
#include <aurore/scene/scene.hpp>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>

using namespace aurore::scene;
using aurore::ecs::Entity;
using aurore::ecs::Transform;

namespace {
std::filesystem::path temp_scene_path(const std::string& name) {
    return std::filesystem::temp_directory_path() / ("aurore_scene_test_" + name + ".json");
}
} // namespace

TEST_CASE("Scene save/load round-trip: multi-level hierarchy with Transform data", "[scene]") {
    Scene original;
    Entity root = original.registry().create();
    Entity child = original.registry().create();
    Entity grandchild = original.registry().create();

    original.registry().emplace<Transform>(root, Transform{.position = {1.0F, 2.0F, 3.0F}});
    original.registry().emplace<Transform>(child, Transform{.position = {4.0F, 5.0F, 6.0F}});
    original.registry().emplace<Transform>(grandchild, Transform{.position = {7.0F, 8.0F, 9.0F}});
    original.set_parent(child, root);
    original.set_parent(grandchild, child);

    const auto path = temp_scene_path("round_trip");
    original.save(path);

    Scene loaded;
    loaded.load(path);
    std::filesystem::remove(path);

    // Collect loaded entities via the Transform pool (order matches
    // save order, since load creates entities in file-array order and
    // save wrote them in Transform-pool-iteration order).
    std::vector<Entity> loaded_entities;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(loaded.registry())) {
        (void)transform;
        loaded_entities.push_back(entity);
    }
    REQUIRE(loaded_entities.size() == 3);

    Entity loaded_root = loaded_entities[0];
    Entity loaded_child = loaded_entities[1];
    Entity loaded_grandchild = loaded_entities[2];

    CHECK(loaded.registry().get<Transform>(loaded_root).position.x == 1.0F);
    CHECK(loaded.registry().get<Transform>(loaded_child).position.x == 4.0F);
    CHECK(loaded.registry().get<Transform>(loaded_grandchild).position.x == 7.0F);

    // Hierarchy shape reproduced (by local structure, not raw Entity
    // values - those are expected to differ between Scene instances).
    CHECK_FALSE(loaded.registry().has<Parent>(loaded_root));
    REQUIRE(loaded.registry().has<Parent>(loaded_child));
    CHECK(loaded.registry().get<Parent>(loaded_child).parent == loaded_root);
    REQUIRE(loaded.registry().has<Parent>(loaded_grandchild));
    CHECK(loaded.registry().get<Parent>(loaded_grandchild).parent == loaded_child);

    REQUIRE(loaded.registry().has<Children>(loaded_root));
    CHECK(loaded.registry().get<Children>(loaded_root).children ==
          std::vector<Entity>{loaded_child});
    REQUIRE(loaded.registry().has<Children>(loaded_child));
    CHECK(loaded.registry().get<Children>(loaded_child).children ==
          std::vector<Entity>{loaded_grandchild});
}

TEST_CASE("Scene save/load round-trip: entities are independent of original Entity handle values",
          "[scene]") {
    Scene original;
    Entity e = original.registry().create();
    original.registry().emplace<Transform>(e, Transform{.position = {42.0F, 0.0F, 0.0F}});

    const auto path = temp_scene_path("handle_independence");
    original.save(path);

    Scene loaded;
    loaded.load(path);
    std::filesystem::remove(path);

    // Loaded scene's Registry is fresh - reconstructed handles are not
    // required (and not expected) to numerically equal the original's.
    std::size_t count = 0;
    for (auto [entity, transform] : aurore::ecs::View<Transform>(loaded.registry())) {
        (void)entity;
        CHECK(transform.position.x == 42.0F);
        ++count;
    }
    CHECK(count == 1);
}

TEST_CASE("Scene::load rejects a non-contiguous entity id", "[scene]") {
    const auto path = temp_scene_path("malformed_noncontiguous");
    {
        std::ofstream file(path);
        file << R"({"version": 1, "entities": [{"id": 0, "parent_ref": null, "components": {}},
                                                 {"id": 5, "parent_ref": null, "components": {}}]})";
    }

    Scene scene;
    CHECK_THROWS(scene.load(path));
    std::filesystem::remove(path);
}

TEST_CASE("Scene::load rejects an out-of-range parent_ref", "[scene]") {
    const auto path = temp_scene_path("malformed_parent_ref");
    {
        std::ofstream file(path);
        file << R"({"version": 1, "entities": [{"id": 0, "parent_ref": 99, "components": {}}]})";
    }

    Scene scene;
    CHECK_THROWS(scene.load(path));
    std::filesystem::remove(path);
}

TEST_CASE("Scene::load rejects an unsupported version", "[scene]") {
    const auto path = temp_scene_path("malformed_version");
    {
        std::ofstream file(path);
        file << R"({"version": 999, "entities": []})";
    }

    Scene scene;
    CHECK_THROWS(scene.load(path));
    std::filesystem::remove(path);
}
