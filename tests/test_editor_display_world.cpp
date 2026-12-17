// 0033:T003 (ADR-0030 section 5, spec R7): the editor's display matrices of Play. A moved root and
// its descendants draw at the blended pose while the registry keeps the tick state; paused, after
// a Step, on a snap and outside Play nothing is overridden; on the committed starter scene a
// falling crate and its lid draw blended through the Play session. 0034:T003 (ADR-0031): the
// character's body turns with its root in Play, keeps the tick yaw paused, is restored exactly at
// Stop and never pulls in the follow camera. Window-free and ImGui-free.

#include <aurore/core/math.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/simulation/camera_system.hpp>
#include <aurore/simulation/character_system.hpp>
#include <aurore/simulation/display_poses.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/world_transform.hpp>

#include <array>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <numbers>
#include <string>
#include <tuple>
#include <vector>

#include "../editor/display_world.hpp"
#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"

using aurore::core::Mat4;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Registry;
using aurore::editor::DisplayWorld;
using aurore::editor::PlaySession;
using aurore::editor::PlayStartStatus;
using aurore::editor::SelectionState;
using aurore::physics::MotionType;
using aurore::scene_io::Scene;
using aurore::simulation::DisplayPoses;
using aurore::world::Children;
using aurore::world::Parent;
using aurore::world::RigidBody;
using aurore::world::Transform;
using aurore::world::WorldTransform;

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
    REQUIRE(scene->load(starter_path()));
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
    aurore::world::propagate_world_transforms(registry);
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

namespace {

Entity named(Registry& registry, const std::string& name) {
    for (auto [entity, value] : aurore::ecs::View<aurore::ecs::Name>(registry)) {
        if (value.value == name) {
            return entity;
        }
    }
    return kNullEntity;
}

std::vector<std::uint32_t> transform_bits(const Transform& transform) {
    const auto& p = transform.position;
    const auto& r = transform.rotation;
    const auto& s = transform.scale;
    return {std::bit_cast<std::uint32_t>(p.x), std::bit_cast<std::uint32_t>(p.y),
            std::bit_cast<std::uint32_t>(p.z), std::bit_cast<std::uint32_t>(r.w),
            std::bit_cast<std::uint32_t>(r.x), std::bit_cast<std::uint32_t>(r.y),
            std::bit_cast<std::uint32_t>(r.z), std::bit_cast<std::uint32_t>(s.x),
            std::bit_cast<std::uint32_t>(s.y), std::bit_cast<std::uint32_t>(s.z)};
}

// The ground front (local -Z on the XZ plane) of `rotation`.
Vec3 front_of(const glm::quat& rotation) {
    const Vec3 front = rotation * Vec3{0.0F, 0.0F, -1.0F};
    return glm::normalize(Vec3{front.x, 0.0F, front.z});
}

constexpr std::array<const char*, 3> kBodyParts{"Torso", "Head", "Visor"};

} // namespace

// 0034:T003 (ADR-0031 sections 3, 5 and 6; ADR-0026): the starter scene's body in the editor's
// Play session. The facing turns the root and the body follows it through DisplayWorld; Pause and
// Step keep the tick yaw; Stop restores the authored rotation and the body exactly.
TEST_CASE("Play on the starter scene turns the character's body toward its walk and Stop restores "
          "it",
          "[editor][play][display][character]") {
    auto scene = std::make_unique<Scene>();
    REQUIRE(scene->load(starter_path()));
    Registry& authored = scene->registry();
    const Entity authored_player = named(authored, "Player");
    REQUIRE(authored_player != kNullEntity);
    std::vector<std::vector<std::uint32_t>> authored_bits{
        transform_bits(authored.get<Transform>(authored_player))};
    for (const char* part : kBodyParts) {
        const Entity entity = named(authored, part);
        REQUIRE(entity != kNullEntity);
        REQUIRE(authored.get<Parent>(entity).parent == authored_player);
        authored_bits.push_back(transform_bits(authored.get<Transform>(entity)));
    }
    const glm::quat authored_rotation = authored.get<Transform>(authored_player).rotation;

    SelectionState selection;
    PlaySession session;
    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
    Registry& registry = scene->registry();
    const Entity player = named(registry, "Player");
    REQUIRE(session.character_entity() == player);
    const auto rotation = [&] { return registry.get<Transform>(player).rotation; };
    for (int i = 0; i < 10; ++i) { // settles without input: the facing is kept
        REQUIRE(session.advance(scene, selection, kTick).stepped);
    }
    CHECK(rotation() == authored_rotation);

    // Walk "right": one tick turns the root one 12-degree step toward the move direction.
    aurore::input::ActionState right;
    right.move = {.x = 1.0F, .y = 0.0F};
    const Vec3 direction =
        aurore::simulation::planar_move_direction(right.move, session.reference_yaw());
    const float step = glm::radians(aurore::simulation::kCharacterTurnRateDegreesPerSecond) * kTick;
    const glm::quat before_turn = rotation();
    REQUIRE(session.advance(scene, selection, kTick, right).stepped);
    CHECK(rotation() == aurore::simulation::character_facing(before_turn, direction, step));

    // A frame of 1.5 ticks: the root and its body draw at the blended yaw between the two ticks.
    REQUIRE(session.advance(scene, selection, kTick * 1.5F, right).stepped);
    aurore::world::propagate_world_transforms(registry);
    DisplayWorld display;
    display.rebuild(registry, session.display_poses(), session.display_alpha());
    const Transform& live = registry.get<Transform>(player);
    const Transform blended = session.display_transform(player, live);
    CHECK(blended.rotation != live.rotation);
    const Mat4 root_world = local_matrix(blended);
    REQUIRE(display.find(player) != nullptr);
    CHECK(*display.find(player) == root_world);
    for (const char* part : kBodyParts) {
        const Entity entity = named(registry, part);
        REQUIRE(display.find(entity) != nullptr);
        CHECK(*display.find(entity) == root_world * local_matrix(registry.get<Transform>(entity)));
        // The registry keeps the tick state: the body's world is the live root's.
        CHECK(registry.get<WorldTransform>(entity).matrix ==
              local_matrix(live) * local_matrix(registry.get<Transform>(entity)));
    }

    // Pause keeps the tick yaw whatever the input; a Step turns one step; both draw the tick state.
    session.pause();
    const glm::quat paused = rotation();
    CHECK_FALSE(session.advance(scene, selection, 0.25F, right).stepped);
    CHECK(rotation() == paused);
    display.rebuild(registry, session.display_poses(), session.display_alpha());
    CHECK(display.size() == 0);
    REQUIRE(session.step_once(scene, selection, right).stepped);
    CHECK(rotation() == aurore::simulation::character_facing(paused, direction, step));
    display.rebuild(registry, session.display_poses(), session.display_alpha());
    CHECK(display.size() == 0);
    session.resume();

    // Walking on, the front reaches the walking direction and stays there at rest.
    for (int i = 0; i < 15; ++i) {
        REQUIRE(session.advance(scene, selection, kTick, right).stepped);
    }
    CHECK(glm::length(front_of(rotation()) - direction) < 1e-4F);
    const glm::quat reached = rotation();
    for (int i = 0; i < 20; ++i) {
        REQUIRE(session.advance(scene, selection, kTick).stepped);
    }
    CHECK(rotation() == reached);

    // Stop restores the authored root and body bit for bit.
    REQUIRE(session.stop(scene, selection));
    Registry& restored = scene->registry();
    const Entity restored_player = named(restored, "Player");
    REQUIRE(restored_player != kNullEntity);
    std::vector<std::vector<std::uint32_t>> restored_bits{
        transform_bits(restored.get<Transform>(restored_player))};
    for (const char* part : kBodyParts) {
        const Entity entity = named(restored, part);
        REQUIRE(entity != kNullEntity);
        CHECK(restored.get<Parent>(entity).parent == restored_player);
        restored_bits.push_back(transform_bits(restored.get<Transform>(entity)));
    }
    CHECK(restored_bits == authored_bits);
}

// 0034:T003 (ADR-0031 section 5, ADR-0029): the body has no collider, so the follow camera's
// sphere cast never sees it: the same walk and look give the same camera with and without it.
TEST_CASE("The character's body never pulls in the follow camera's boom",
          "[editor][play][camera][character]") {
    const auto run = [](bool with_body) {
        auto scene = std::make_unique<Scene>();
        REQUIRE(scene->load(starter_path()));
        if (!with_body) {
            // Moved far away instead of deleted: the same entities, out of any cast.
            for (const char* part : kBodyParts) {
                const Entity entity = named(scene->registry(), part);
                REQUIRE(entity != kNullEntity);
                scene->registry().get<Transform>(entity).position.y += 500.0F;
            }
        }
        SelectionState selection;
        PlaySession session;
        REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
        REQUIRE(session.camera_system() != nullptr);
        REQUIRE(session.camera_system()->active());
        aurore::input::ActionState walk_and_look;
        walk_and_look.move = {.x = 0.6F, .y = 0.8F};
        walk_and_look.look = {.x = 40.0F, .y = 25.0F}; // turns and tilts the boom over the body
        std::vector<std::array<float, 6>> states;
        for (int i = 0; i < 10; ++i) { // at the spawn, before the walk takes it near the props
            REQUIRE(session.advance(scene, selection, kTick).stepped);
        }
        const float spawn_boom = session.camera_system()->boom();
        for (int i = 0; i < 60; ++i) {
            REQUIRE(session
                        .advance(scene, selection, kTick,
                                 i < 40 ? walk_and_look : aurore::input::ActionState{})
                        .stepped);
            const auto* camera = session.camera_system();
            states.push_back({camera->pivot().x, camera->pivot().y, camera->pivot().z,
                              camera->yaw(), camera->pitch(), camera->boom()});
        }
        const float distance =
            scene->registry()
                .get<aurore::world::Camera>(session.camera_system()->camera_entity())
                .distance;
        REQUIRE(session.stop(scene, selection));
        return std::tuple{states, spawn_boom, distance};
    };
    const auto [with_body, spawn_boom, distance] = run(true);
    const auto [without_body, unused_boom, unused_distance] = run(false);
    CHECK(with_body == without_body);
    // The pivot sits inside the head, yet at the spawn the boom has its full length.
    CHECK(std::abs(spawn_boom - distance) < 1e-3F);
}
