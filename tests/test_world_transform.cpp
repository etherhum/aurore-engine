#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/world_transform.hpp>

#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/epsilon.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

using namespace aurore::scene_io;
using namespace aurore::world;
using aurore::ecs::Entity;
using aurore::world::Transform;

namespace {
[[nodiscard]] bool mat4_approx_equal(const aurore::core::Mat4& a, const aurore::core::Mat4& b) {
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            if (!glm::epsilonEqual(a[col][row], b[col][row], 0.0001F)) {
                return false;
            }
        }
    }
    return true;
}
} // namespace

TEST_CASE("propagate_world_transforms: root entity's world == its local transform", "[scene]") {
    Scene scene;
    Entity root = scene.registry().create();
    scene.registry().emplace<Transform>(root, Transform{.position = {1.0F, 2.0F, 3.0F}});

    propagate_world_transforms(scene.registry());

    REQUIRE(scene.registry().has<WorldTransform>(root));
    const auto expected =
        glm::translate(aurore::core::Mat4{1.0F}, aurore::core::Vec3{1.0F, 2.0F, 3.0F});
    CHECK(mat4_approx_equal(scene.registry().get<WorldTransform>(root).matrix, expected));
}

TEST_CASE("propagate_world_transforms: 2-level hierarchy composes parent_world * child_local",
          "[scene]") {
    Scene scene;
    Entity root = scene.registry().create();
    Entity child = scene.registry().create();

    scene.registry().emplace<Transform>(root, Transform{.position = {5.0F, 0.0F, 0.0F}});
    scene.registry().emplace<Transform>(child, Transform{.position = {0.0F, 2.0F, 0.0F}});
    scene.set_parent(child, root);

    propagate_world_transforms(scene.registry());

    const auto root_world =
        glm::translate(aurore::core::Mat4{1.0F}, aurore::core::Vec3{5.0F, 0.0F, 0.0F});
    const auto child_local =
        glm::translate(aurore::core::Mat4{1.0F}, aurore::core::Vec3{0.0F, 2.0F, 0.0F});
    const auto expected_child_world = root_world * child_local;

    REQUIRE(scene.registry().has<WorldTransform>(root));
    REQUIRE(scene.registry().has<WorldTransform>(child));
    CHECK(mat4_approx_equal(scene.registry().get<WorldTransform>(root).matrix, root_world));
    CHECK(mat4_approx_equal(scene.registry().get<WorldTransform>(child).matrix,
                            expected_child_world));
}

TEST_CASE(
    "propagate_world_transforms: 3-level hierarchy with rotation and scale composes correctly",
    "[scene]") {
    Scene scene;
    Entity root = scene.registry().create();
    Entity mid = scene.registry().create();
    Entity leaf = scene.registry().create();

    Transform root_t{};
    root_t.position = {1.0F, 0.0F, 0.0F};
    scene.registry().emplace<Transform>(root, root_t);

    Transform mid_t{};
    mid_t.rotation = glm::angleAxis(glm::radians(90.0F), aurore::core::Vec3{0.0F, 1.0F, 0.0F});
    scene.registry().emplace<Transform>(mid, mid_t);

    Transform leaf_t{};
    leaf_t.scale = {2.0F, 2.0F, 2.0F};
    scene.registry().emplace<Transform>(leaf, leaf_t);

    scene.set_parent(mid, root);
    scene.set_parent(leaf, mid);

    propagate_world_transforms(scene.registry());

    const auto root_world =
        glm::translate(aurore::core::Mat4{1.0F}, aurore::core::Vec3{1.0F, 0.0F, 0.0F});
    const auto mid_local = glm::mat4_cast(mid_t.rotation);
    const auto mid_world = root_world * mid_local;
    const auto leaf_local =
        glm::scale(aurore::core::Mat4{1.0F}, aurore::core::Vec3{2.0F, 2.0F, 2.0F});
    const auto leaf_world = mid_world * leaf_local;

    CHECK(mat4_approx_equal(scene.registry().get<WorldTransform>(root).matrix, root_world));
    CHECK(mat4_approx_equal(scene.registry().get<WorldTransform>(mid).matrix, mid_world));
    CHECK(mat4_approx_equal(scene.registry().get<WorldTransform>(leaf).matrix, leaf_world));
}

TEST_CASE(
    "propagate_world_transforms: an entity without Transform is skipped, doesn't break siblings",
    "[scene]") {
    Scene scene;
    Entity root = scene.registry().create();
    Entity no_transform_child = scene.registry().create();
    Entity normal_child = scene.registry().create();

    scene.registry().emplace<Transform>(root, Transform{});
    scene.registry().emplace<Transform>(normal_child, Transform{.position = {9.0F, 0.0F, 0.0F}});
    // no_transform_child intentionally has no Transform component.
    scene.set_parent(no_transform_child, root);
    scene.set_parent(normal_child, root);

    propagate_world_transforms(scene.registry());

    CHECK_FALSE(scene.registry().has<WorldTransform>(no_transform_child));
    REQUIRE(scene.registry().has<WorldTransform>(normal_child));
}
