#include <aurore/scene_io/scene.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <catch2/catch_test_macros.hpp>

using namespace aurore::scene_io;
using namespace aurore::world;
using aurore::ecs::Entity;

TEST_CASE("Scene::set_parent attaches child under parent, both consistent", "[scene]") {
    Scene scene;
    Entity parent = scene.registry().create();
    Entity child = scene.registry().create();

    scene.set_parent(child, parent);

    REQUIRE(scene.registry().has<Parent>(child));
    CHECK(scene.registry().get<Parent>(child).parent == parent);

    REQUIRE(scene.registry().has<Children>(parent));
    const auto& siblings = scene.registry().get<Children>(parent).children;
    CHECK(siblings.size() == 1);
    CHECK(siblings[0] == child);
}

TEST_CASE("Scene::clear_parent detaches child, becomes root", "[scene]") {
    Scene scene;
    Entity parent = scene.registry().create();
    Entity child = scene.registry().create();
    scene.set_parent(child, parent);

    scene.clear_parent(child);

    CHECK_FALSE(scene.registry().has<Parent>(child));
    REQUIRE(scene.registry().has<Children>(parent));
    CHECK(scene.registry().get<Children>(parent).children.empty());
}

TEST_CASE("Scene::clear_parent on a root entity (no Parent) is a safe no-op", "[scene]") {
    Scene scene;
    Entity root = scene.registry().create();
    scene.clear_parent(root); // should not throw/assert
    CHECK_FALSE(scene.registry().has<Parent>(root));
}

TEST_CASE("Scene::set_parent supports re-parenting: old parent's Children updated", "[scene]") {
    Scene scene;
    Entity parent_a = scene.registry().create();
    Entity parent_b = scene.registry().create();
    Entity child = scene.registry().create();

    scene.set_parent(child, parent_a);
    REQUIRE(scene.registry().get<Children>(parent_a).children.size() == 1);

    scene.set_parent(child, parent_b);

    // Removed from parent_a's Children, added to parent_b's Children.
    CHECK(scene.registry().get<Children>(parent_a).children.empty());
    REQUIRE(scene.registry().has<Children>(parent_b));
    const auto& b_children = scene.registry().get<Children>(parent_b).children;
    CHECK(b_children.size() == 1);
    CHECK(b_children[0] == child);
    CHECK(scene.registry().get<Parent>(child).parent == parent_b);
}

TEST_CASE("Scene hierarchy: interleaved attach/detach across several entities stays consistent",
          "[scene]") {
    Scene scene;
    Entity root = scene.registry().create();
    Entity a = scene.registry().create();
    Entity b = scene.registry().create();
    Entity c = scene.registry().create();

    scene.set_parent(a, root);
    scene.set_parent(b, root);
    scene.set_parent(c, a); // c is a's child, a's grandchild of root

    CHECK(scene.registry().get<Children>(root).children.size() == 2);
    CHECK(scene.registry().get<Children>(a).children.size() == 1);
    CHECK(scene.registry().get<Parent>(c).parent == a);

    scene.clear_parent(b);
    CHECK(scene.registry().get<Children>(root).children.size() == 1);
    CHECK_FALSE(scene.registry().has<Parent>(b));

    // Re-parent c from a to root directly.
    scene.set_parent(c, root);
    CHECK(scene.registry().get<Children>(a).children.empty());
    CHECK(scene.registry().get<Children>(root).children.size() == 2);
    CHECK(scene.registry().get<Parent>(c).parent == root);
}
