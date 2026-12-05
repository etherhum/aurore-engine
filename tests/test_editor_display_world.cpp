// 0033:T003 (ADR-0030 section 5, spec R7): the editor's display matrices of Play. A moved root and
// its descendants draw at the blended pose while the registry keeps the tick state; paused, after
// a Step, on a snap and outside Play nothing is overridden; on the committed starter scene a
// falling crate and its lid draw blended through the Play session. Window-free and ImGui-free.

#include <aurore/core/math.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/scene/hierarchy_components.hpp>
#include <aurore/scene/scene.hpp>
#include <aurore/scene/world_transform.hpp>
#include <aurore/simulation/display_poses.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <numbers>

#include "../editor/display_world.hpp"
#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"

using aurore::core::Mat4;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Registry;
using aurore::ecs::RigidBody;
using aurore::ecs::Transform;
using aurore::editor::DisplayWorld;
using aurore::editor::PlaySession;
using aurore::editor::PlayStartStatus;
using aurore::editor::SelectionState;
using aurore::physics::MotionType;
using aurore::scene::Children;
using aurore::scene::Parent;
using aurore::scene::Scene;
using aurore::scene::WorldTransform;
using aurore::simulation::DisplayPoses;

namespace {

constexpr float kTick = 1.0F / 60.0F;

Mat4 local_matrix(const Transform& transform) {
    Mat4 matrix{1.0F};
    matrix = glm::translate(matrix, transform.position);
    matrix *= glm::mat4_cast(transform.rotation);
    matrix = glm::scale(matrix, transform.scale);
    return matrix;
}

Entity add(Registry& registry, const Transform& transform) {
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity, transform);
    return entity;
}

void attach(Registry& registry, Entity parent, Entity child) {
    registry.emplace<Parent>(child, Parent{.parent = parent});
    if (!registry.has<Children>(parent)) {
        registry.emplace<Children>(parent, Children{});
    }
    registry.get<Children>(parent).children.push_back(child);
}

// One tick of `poses` that moves `root` (the record's "character") by `step`.
void tick(Registry& registry, DisplayPoses& poses, Entity root, Vec3 step, glm::quat turn) {
    poses.before_tick(registry, root, nullptr);
    Transform& transform = registry.get<Transform>(root);
    transform.position += step;
    transform.rotation = glm::normalize(turn * transform.rotation);
    poses.after_tick(registry, root, nullptr);
}

void no_prepare(Scene& /*scene*/) {}

} // namespace

TEST_CASE("Display matrices recompose a blended root and its descendants",
          "[editor][play][display]") {
    Registry registry;
    const Entity root =
        add(registry, Transform{.position = {1.0F, 0.0F, 0.0F}, .scale = {2.0F, 2.0F, 2.0F}});
    const Entity child = add(registry, Transform{.position = {0.0F, 0.5F, 0.0F}});
    const Entity grandchild = add(registry, Transform{.position = {0.25F, 0.0F, 0.0F}});
    const Entity no_transform = registry.create();
    const Entity other = add(registry, Transform{.position = {-3.0F, 0.0F, 0.0F}});
    attach(registry, root, child);
    attach(registry, child, grandchild);
    attach(registry, root, no_transform);

    DisplayPoses poses;
    DisplayWorld display;
    display.rebuild(registry, poses, 0.5F);
    CHECK(display.size() == 0); // empty poses: outside Play

    const glm::quat turn = glm::angleAxis(std::numbers::pi_v<float> / 6.0F, Vec3{0.0F, 1.0F, 0.0F});
    tick(registry, poses, root, {0.0F, 0.0F, 1.0F}, turn); // first tick: snaps
    display.rebuild(registry, poses, 0.5F);
    CHECK(display.size() == 0);

    const Transform before = registry.get<Transform>(root);
    tick(registry, poses, root, {0.0F, 0.0F, 1.0F}, turn);
    const Transform after = registry.get<Transform>(root);
    display.rebuild(registry, poses, 0.5F);
    CHECK(display.size() == 3); // root, child, grandchild; not the transform-less child or `other`

    const Transform blended = poses.transform(root, after, 0.5F);
    REQUIRE(blended.position != after.position);
    const Mat4 root_world = local_matrix(blended);
    REQUIRE(display.find(root) != nullptr);
    CHECK(*display.find(root) == root_world);
    const Mat4 child_world = root_world * local_matrix(registry.get<Transform>(child));
    REQUIRE(display.find(child) != nullptr);
    CHECK(*display.find(child) == child_world);
    REQUIRE(display.find(grandchild) != nullptr);
    CHECK(*display.find(grandchild) ==
          child_world * local_matrix(registry.get<Transform>(grandchild)));
    CHECK(display.find(no_transform) == nullptr);
    CHECK(display.find(other) == nullptr);
    // Halfway between the two tick states, with the live scale.
    const Vec3 shown = Vec3((*display.find(root))[3]);
    CHECK(std::abs(shown.z - (0.5F * (before.position.z + after.position.z))) < 1e-5F);
    CHECK(std::abs(glm::length(Vec3((*display.find(root))[0])) - 2.0F) < 1e-5F);
    // Only reads: the registry keeps the tick state.
    CHECK(registry.get<Transform>(root).position == after.position);

    // Alpha 1 (paused, after a Step) is the tick state: nothing to override.
    display.rebuild(registry, poses, 1.0F);
    CHECK(display.size() == 0);
    // An edit since the tick snaps: the live Transform draws.
    registry.get<Transform>(root).position.x += 1.0F;
    display.rebuild(registry, poses, 0.5F);
    CHECK(display.size() == 0);
    registry.get<Transform>(root).position.x -= 1.0F;

    // A reset (Stop) leaves nothing; clear() too.
    display.rebuild(registry, poses, 0.5F);
    CHECK(display.size() == 3);
    display.clear();
    CHECK(display.size() == 0);
    poses.reset();
    display.rebuild(registry, poses, 0.5F);
    CHECK(display.size() == 0);
}

namespace {

std::filesystem::path starter_path() {
    return std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes" /
           "starter_scene.json";
}

// The first dynamic root with children in `registry` (a starter-scene crate with its lid).
Entity first_crate(Registry& registry) {
    for (auto [entity, body] : aurore::ecs::View<RigidBody>(registry)) {
        if (body.motion_type == MotionType::Dynamic && !registry.has<Parent>(entity) &&
            registry.has<Children>(entity)) {
            return entity;
        }
    }
    return kNullEntity;
}

} // namespace

TEST_CASE("Play on the starter scene draws a falling crate and its lid at the blended pose",
          "[editor][play][display][physics]") {
    auto scene = std::make_unique<Scene>();
    scene->load(starter_path());
    // Lift one crate in the authored scene so it falls in Play.
    const Entity authored_crate = first_crate(scene->registry());
    REQUIRE(authored_crate != kNullEntity);
    scene->registry().get<Transform>(authored_crate).position.y += 1.5F;

    SelectionState selection;
    PlaySession session;
    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
    Registry& registry = scene->registry();
    const Entity crate = first_crate(registry);
    REQUIRE(crate != kNullEntity);
    REQUIRE(registry.get<Transform>(crate).position.y > 1.0F);
    const Entity lid = registry.get<Children>(crate).children.front();

    DisplayWorld display;
    REQUIRE(session.advance(scene, selection, kTick).stepped);
    REQUIRE(session.advance(scene, selection, kTick * 1.5F).stepped);
    aurore::scene::propagate_world_transforms(registry);
    display.rebuild(registry, session.display_poses(), session.display_alpha());

    const Transform& live = registry.get<Transform>(crate);
    const Mat4 crate_world = local_matrix(session.display_transform(crate, live));
    REQUIRE(display.find(crate) != nullptr);
    CHECK(*display.find(crate) == crate_world);
    REQUIRE(display.find(lid) != nullptr);
    CHECK(*display.find(lid) == crate_world * local_matrix(registry.get<Transform>(lid)));
    // The drawn crate is above its tick state (it falls); the WorldTransform is the tick state.
    const Mat4& tick_world = registry.get<WorldTransform>(crate).matrix;
    CHECK(tick_world == local_matrix(live));
    CHECK((*display.find(crate))[3].y > tick_world[3].y);
    // Static bodies are never overridden.
    for (auto [entity, body] : aurore::ecs::View<RigidBody>(registry)) {
        if (body.motion_type == MotionType::Static) {
            CHECK(display.find(entity) == nullptr);
        }
    }

    // Paused and after a Step the tick state draws.
    session.pause();
    display.rebuild(registry, session.display_poses(), session.display_alpha());
    CHECK(display.size() == 0);
    REQUIRE(session.step_once(scene, selection).stepped);
    display.rebuild(registry, session.display_poses(), session.display_alpha());
    CHECK(display.size() == 0);

    // Stop restores the authored scene; nothing is overridden there.
    REQUIRE(session.stop(scene, selection));
    display.rebuild(scene->registry(), session.display_poses(), session.display_alpha());
    CHECK(display.size() == 0);
}
