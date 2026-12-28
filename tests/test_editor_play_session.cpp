#include <aurore/core/asset_id.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/scene_io/component_serialization.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/simulation/character_system.hpp>
#include <aurore/simulation/physics_sync.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/environment_settings.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

#include "../editor/demo_color.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"
#include "physics_frames.hpp"

using aurore::core::AssetId;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Name;
using aurore::ecs::Registry;
using aurore::editor::capture_entity;
using aurore::editor::copy_scene_for_play;
using aurore::editor::count_physics_bodies;
using aurore::editor::DemoColor;
using aurore::editor::EditHistory;
using aurore::editor::PlaySession;
using aurore::editor::PlayStartStatus;
using aurore::editor::SelectionState;
using aurore::physics::BoxShape;
using aurore::physics::kMaxBodies;
using aurore::physics::MotionType;
using aurore::physics::PhysicsBackend;
using aurore::physics::SphereShape;
using aurore::scene_io::Scene;
using aurore::simulation::PhysicsSync;
using aurore::world::CharacterController;
using aurore::world::Children;
using aurore::world::Collider;
using aurore::world::EnvironmentSettings;
using aurore::world::Light;
using aurore::world::LightType;
using aurore::world::MaterialRef;
using aurore::world::MeshRenderer;
using aurore::world::Parent;
using aurore::world::RigidBody;
using aurore::world::Transform;

namespace {

constexpr float kTick = 1.0F / 60.0F;

struct Fixture {
    std::unique_ptr<Scene> scene = std::make_unique<Scene>();
    Entity floor = kNullEntity;
    Entity box = kNullEntity;
    Entity lamp = kNullEntity;
    Entity bulb = kNullEntity;
    Entity leaf = kNullEntity;
    Entity player = kNullEntity;
};

Entity add(Scene& scene, const Transform& transform, const char* name,
           Entity parent = kNullEntity) {
    auto& registry = scene.registry();
    const Entity entity = registry.create();
    registry.emplace<Transform>(entity, transform);
    registry.emplace<Name>(entity, Name{.value = name});
    if (parent != kNullEntity) {
        scene.set_parent(entity, parent);
    }
    return entity;
}

// Every component_registry() entry, DemoColor, a three-level hierarchy, a dynamic body that falls
// onto a static one, a character and an environment.
Fixture make_fixture() {
    Fixture f;
    Scene& scene = *f.scene;
    auto& registry = scene.registry();
    f.floor = add(scene, Transform{.position = {0.0F, -0.5F, 0.0F}}, "Floor");
    registry.emplace<RigidBody>(f.floor, RigidBody{.motion_type = MotionType::Static});
    registry.emplace<Collider>(f.floor,
                               Collider{.shape = BoxShape{.half_extents = {4.0F, 0.5F, 4.0F}}});
    registry.emplace<MeshRenderer>(f.floor, MeshRenderer{.mesh = AssetId::generate()});
    registry.emplace<MaterialRef>(f.floor, MaterialRef{.material = AssetId::generate()});
    registry.emplace<DemoColor>(f.floor, DemoColor{.r = 0.1F, .g = 0.2F, .b = 0.3F});

    f.box = add(scene,
                Transform{.position = {0.1F, 3.0F, -0.2F},
                          .rotation = glm::angleAxis(0.4F, Vec3{0.0F, 0.0F, 1.0F}),
                          .scale = {1.5F, 1.5F, 1.5F}},
                "Box");
    registry.emplace<RigidBody>(
        f.box, RigidBody{.motion_type = MotionType::Dynamic, .mass = 2.0F, .friction = 0.7F});
    registry.emplace<Collider>(
        f.box, Collider{.center = {0.0F, 0.1F, 0.0F}, .shape = SphereShape{.radius = 0.45F}});

    f.lamp = add(scene, Transform{.position = {2.0F, 4.0F, 1.0F}}, "Lamp");
    registry.emplace<Light>(f.lamp, Light{.type = LightType::Directional, .intensity = 0.8F});
    f.bulb = add(scene, Transform{.position = {0.0F, -1.0F, 0.0F}}, "Bulb", f.lamp);
    registry.emplace<Light>(f.bulb, Light{.type = LightType::Spot,
                                          .range = 6.0F,
                                          .inner_angle_degrees = 20.5F,
                                          .outer_angle_degrees = 61.0F,
                                          .fog_strength = 0.25F});
    f.leaf = add(scene, Transform{.position = {0.3F, 0.0F, 0.0F}}, "Leaf", f.bulb);
    registry.emplace<MeshRenderer>(f.leaf,
                                   MeshRenderer{.mesh = AssetId::generate(), .first_index = 3});
    registry.emplace<DemoColor>(f.leaf, DemoColor{.r = 0.9F, .g = 0.8F, .b = 0.7F});

    // The Play character (ADR-0028), standing on the floor away from the falling box.
    f.player = add(scene, Transform{.position = {2.5F, 0.0F, 2.5F}}, "Player");
    registry.emplace<CharacterController>(f.player, CharacterController{.walk_speed = 3.0F});
    registry.emplace<aurore::world::Animator>(
        f.player, aurore::world::Animator{.idle = "Idle_Loop", .run = "kept"}); // ADR-0057
    // The Play camera's settings (ADR-0029 section 1), on the character's own entity.
    registry.emplace<aurore::world::Camera>(f.player, aurore::world::Camera{.distance = 5.0F});
    // A small generated terrain (ADR-0035, 0037:T001), its data carried by the copy too.
    const aurore::ecs::Entity ground =
        add(scene, Transform{.position = {0.0F, -40.0F, 0.0F}}, "Ground");
    aurore::world::Terrain terrain_settings{};
    terrain_settings.sample_count = 65;
    // It collides in Play (0037:T001a): low enough to stay under the floor and the character.
    terrain_settings.height_scale = 10.0F;
    registry.emplace<aurore::world::Terrain>(
        ground, aurore::procedural::make_generated_terrain(terrain_settings));
    // The vegetation, on the terrain's entity (ADR-0037 section 7, 0038:T002).
    aurore::world::Vegetation vegetation;
    aurore::world::PlantType fern;
    fern.name = "fern";
    vegetation.plant_types.push_back(fern);
    vegetation.instances.push_back(aurore::world::PlantInstance{
        .plant_type = 0, .position = {1.0F, 2.0F, 3.0F}, .yaw = 0.5F, .scale = 1.2F});
    registry.emplace<aurore::world::Vegetation>(ground, std::move(vegetation));

    scene.set_environment(EnvironmentSettings{
        .asset = AssetId::generate(), .intensity = 1.25F, .yaw_degrees = 30.0F, .visible = true});
    // The exposure and the sky are scene data too (ADR-0033 section 6).
    scene.set_exposure({.ev100 = 13.5F});
    scene.set_sky(
        aurore::world::SkySettings{.aerosol_density = 2.0F, .ground_albedo = {0.1F, 0.2F, 0.3F}});
    // The fog too (ADR-0034 section 7, 0036:T003).
    scene.set_fog(aurore::world::FogSettings{.density = 0.07F, .base_height = 1.5F});
    // And the wind (ADR-0037 section 5, 0038:T002).
    scene.set_wind(aurore::world::WindSettings{.velocity = {0.5F, 0.0F, -2.0F}, .gustiness = 0.7F});
    // And the clouds and the weather (ADR-0055, 0052:T002).
    scene.set_clouds(aurore::world::CloudSettings{.low_coverage = 0.8F});
    scene.set_particles(aurore::world::ParticleSettings{.leaves = 0.4F}); // ADR-0056
    scene.set_weather(
        aurore::world::Weather{.states = {{.name = "Clear", .conditions = {}}}, .sequence = {}});
    return f;
}

void no_prepare(Scene& /*scene*/) {}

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

// Every live entity with a Transform, with its exact transform bits and its saved components.
struct EntityRecord {
    Entity entity;
    std::vector<std::uint32_t> bits;
    nlohmann::json components;
    Entity parent;
    std::vector<Entity> children;
};

std::vector<EntityRecord> record_scene(Scene& scene) {
    std::vector<EntityRecord> records;
    auto& registry = scene.registry();
    for (auto [entity, transform] : aurore::ecs::View<Transform>(registry)) {
        records.push_back(EntityRecord{
            .entity = entity,
            .bits = transform_bits(transform),
            .components = capture_entity(registry, entity).components,
            .parent =
                registry.has<Parent>(entity) ? registry.get<Parent>(entity).parent : kNullEntity,
            .children = registry.has<Children>(entity) ? registry.get<Children>(entity).children
                                                       : std::vector<Entity>{}});
    }
    return records;
}

void check_same_records(const std::vector<EntityRecord>& expected,
                        const std::vector<EntityRecord>& actual) {
    REQUIRE(actual.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(actual[i].entity == expected[i].entity);
        CHECK(actual[i].bits == expected[i].bits);
        CHECK(actual[i].components == expected[i].components);
        CHECK(actual[i].parent == expected[i].parent);
        CHECK(actual[i].children == expected[i].children);
    }
}

std::string file_text(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The terrain sidecar files a save of `path` wrote beside it (ADR-0035 section 5), sorted.
std::vector<std::filesystem::path> sidecar_files(const std::filesystem::path& path) {
    std::vector<std::filesystem::path> files;
    const std::string prefix = aurore::core::to_utf8(path.stem()) + ".terrain";
    for (const auto& entry : std::filesystem::directory_iterator(path.parent_path())) {
        if (aurore::core::to_utf8(entry.path().filename()).starts_with(prefix)) {
            files.push_back(entry.path());
        }
    }
    std::ranges::sort(files);
    return files;
}

// A save's text with its own file name masked (the sidecar names derive from it), followed by
// the sidecar files' bytes, so two saves under different names compare equal when their content
// is.
std::string saved_scene_text(const std::filesystem::path& path) {
    std::string text = file_text(path);
    const std::string stem = aurore::core::to_utf8(path.stem());
    for (std::size_t at = text.find(stem); at != std::string::npos; at = text.find(stem, at)) {
        text.replace(at, stem.size(), "<scene>");
    }
    for (const std::filesystem::path& sidecar : sidecar_files(path)) {
        text += "|" + aurore::core::to_utf8(sidecar.extension()) + "|" + file_text(sidecar);
    }
    return text;
}

struct ScopedFile {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() /
        ("aurore_play_session_" + AssetId::generate().to_string() + ".json");
    ScopedFile() = default;
    ScopedFile(const ScopedFile&) = delete;
    ScopedFile& operator=(const ScopedFile&) = delete;
    ~ScopedFile() {
        std::error_code ignored;
        for (const std::filesystem::path& sidecar : sidecar_files(path)) {
            std::filesystem::remove(sidecar, ignored);
        }
        std::filesystem::remove(path, ignored);
    }
};

Entity named(Registry& registry, const std::string& name) {
    for (auto [entity, value] : aurore::ecs::View<Name>(registry)) {
        if (value.value == name) {
            return entity;
        }
    }
    return kNullEntity;
}

void add_static_boxes(Scene& scene, std::size_t count) {
    auto& registry = scene.registry();
    for (std::size_t i = 0; i < count; ++i) {
        const Entity entity = registry.create();
        const std::size_t column_index = i % 32;
        const std::size_t row_index = i / 32;
        const auto column = static_cast<float>(column_index);
        const auto row = static_cast<float>(row_index);
        registry.emplace<Transform>(entity,
                                    Transform{.position = {column * 2.0F, 0.0F, row * 2.0F}});
        registry.emplace<RigidBody>(entity, RigidBody{.motion_type = MotionType::Static});
        registry.emplace<Collider>(entity, Collider{});
    }
}

} // namespace

TEST_CASE("The Play copy carries every registered component, the hierarchy and the environment",
          "[editor][play]") {
    Fixture f = make_fixture();
    auto& authored = f.scene->registry();
    // The fixture covers every registry entry, so a new serializable component is copied too.
    for (const auto& entry : aurore::scene_io::component_registry()) {
        bool present = false;
        for (auto [entity, transform] : aurore::ecs::View<Transform>(authored)) {
            present = present || entry.has(authored, entity);
        }
        INFO(entry.name);
        CHECK(present);
    }

    const auto before = record_scene(*f.scene);
    auto copy = copy_scene_for_play(*f.scene);
    check_same_records(before, record_scene(*f.scene)); // the authored scene is untouched

    auto& runtime = copy.scene->registry();
    REQUIRE(copy.handles.size() == before.size());
    const auto runtime_of = [&](Entity authored_entity) {
        for (const auto& remap : copy.handles) {
            if (remap.from == authored_entity) {
                return remap.to;
            }
        }
        return kNullEntity;
    };
    for (const auto& record : before) {
        const Entity mirror = runtime_of(record.entity);
        REQUIRE(runtime.valid(mirror));
        CHECK(runtime.find(authored.get<aurore::ecs::EntityGuid>(record.entity)) == mirror);
        CHECK(capture_entity(runtime, mirror).components == record.components);
        CHECK(transform_bits(runtime.get<Transform>(mirror)) == record.bits);
        CHECK(runtime.has<DemoColor>(mirror) == authored.has<DemoColor>(record.entity));
        if (authored.has<DemoColor>(record.entity)) {
            CHECK(runtime.get<DemoColor>(mirror).r == authored.get<DemoColor>(record.entity).r);
        }
        const Entity runtime_parent =
            runtime.has<Parent>(mirror) ? runtime.get<Parent>(mirror).parent : kNullEntity;
        CHECK(runtime_parent == runtime_of(record.parent));
        std::vector<Entity> mapped_children;
        mapped_children.reserve(record.children.size());
        for (const Entity child : record.children) {
            mapped_children.push_back(runtime_of(child));
        }
        const std::vector<Entity> runtime_children = runtime.has<Children>(mirror)
                                                         ? runtime.get<Children>(mirror).children
                                                         : std::vector<Entity>{};
        CHECK(runtime_children == mapped_children);
    }
    CHECK(copy.scene->environment() == f.scene->environment());
    CHECK(copy.scene->exposure() == f.scene->exposure());
    CHECK(copy.scene->sky() == f.scene->sky());
    CHECK(copy.scene->fog() == f.scene->fog());
    CHECK(copy.scene->wind() == f.scene->wind());
    REQUIRE(copy.scene->clouds().has_value());
    CHECK(copy.scene->clouds() == f.scene->clouds());
    CHECK(copy.scene->particles() == f.scene->particles());
    REQUIRE(copy.scene->weather().has_value());
    CHECK(copy.scene->weather() == f.scene->weather());
    // The two authored bodies and the terrain's height field (0037:T001a).
    CHECK(count_physics_bodies(runtime).total == 3);
}

TEST_CASE("Stop puts back the identical authored scene after simulated frames", "[editor][play]") {
    Fixture f = make_fixture();
    SelectionState selection;
    PlaySession session;
    const Scene* authored_object = f.scene.get();
    const auto before = record_scene(*f.scene);
    ScopedFile saved_before;
    REQUIRE(f.scene->save(saved_before.path));

    const auto started = session.play(f.scene, selection, no_prepare);
    REQUIRE(started.status == PlayStartStatus::Started);
    // The two authored bodies and the terrain's height field (0037:T001a), which Stop's exact
    // restore below proves Play leaves untouched.
    CHECK(started.bodies == 3);
    REQUIRE(session.playing());
    CHECK(f.scene.get() != authored_object);
    const Entity runtime_box = named(f.scene->registry(), "Box");
    for (int i = 0; i < 8; ++i) {
        CHECK(session.advance(f.scene, selection, 0.25F).stepped);
    }
    // The runtime body fell and came to rest on the floor; the authored one never moved.
    CHECK(f.scene->registry().get<Transform>(runtime_box).position.y < 1.0F);

    REQUIRE(session.stop(f.scene, selection));
    CHECK_FALSE(session.playing());
    CHECK(f.scene.get() == authored_object);
    check_same_records(before, record_scene(*f.scene));
    CHECK(f.scene->environment().has_value());
    // No simulated pose or runtime id reaches a save.
    ScopedFile saved_after;
    REQUIRE(f.scene->save(saved_after.path));
    CHECK(saved_scene_text(saved_after.path) == saved_scene_text(saved_before.path));
    CHECK(session.stats().frames == 8);
    CHECK(session.stats().ticks == 120);
    CHECK(session.stats().bodies == 3);
}

TEST_CASE("The selection follows Play and Stop through the copy's handles", "[editor][play]") {
    Fixture f = make_fixture();
    SelectionState selection;
    PlaySession session;
    selection.select(f.scene->registry(), f.box);
    const auto epoch = selection.scene_epoch();

    REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);
    CHECK(selection.scene_epoch() > epoch);
    const Entity selected_in_play = selection.selected(f.scene->registry());
    REQUIRE(selected_in_play != kNullEntity);
    CHECK(f.scene->registry().get<Name>(selected_in_play).value == "Box");

    selection.select(f.scene->registry(), named(f.scene->registry(), "Leaf"));
    REQUIRE(session.stop(f.scene, selection));
    CHECK(selection.selected(f.scene->registry()) == f.leaf);

    // Several, in their order. The one that Play deletes is back after it, but not selected.
    selection.select_all(f.scene->registry(), {f.leaf, f.lamp, f.box});
    REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);
    CHECK(selection.all(f.scene->registry()).size() == 3);
    CHECK(selection.selected(f.scene->registry()) == named(f.scene->registry(), "Box"));
    REQUIRE(session.play_history()->erase(*f.scene, selection, named(f.scene->registry(), "Lamp")));
    REQUIRE(session.stop(f.scene, selection));
    const auto authored = selection.all(f.scene->registry());
    CHECK(std::vector<Entity>(authored.begin(), authored.end()) == std::vector{f.leaf, f.box});
    selection.select(f.scene->registry(), f.leaf);

    // An entity that exists only in Play has no authored origin: Stop clears the selection.
    REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);
    CHECK(selection.selected(f.scene->registry()) == named(f.scene->registry(), "Leaf"));
    const Entity runtime_only = f.scene->registry().create();
    f.scene->registry().emplace<Transform>(runtime_only);
    selection.select(f.scene->registry(), runtime_only);
    REQUIRE(session.stop(f.scene, selection));
    CHECK(selection.selected(f.scene->registry()) == kNullEntity);
}

TEST_CASE("Pause stops stepping and Step advances exactly one tick", "[editor][play]") {
    Fixture f = make_fixture();
    SelectionState selection;
    PlaySession session;
    // The reference: the same copy simulated tick by tick.
    auto reference = copy_scene_for_play(*f.scene);
    auto reference_backend = PhysicsBackend::create();
    PhysicsSync reference_sync(reference.scene->registry(), *reference_backend);
    aurore::test::SyncFrames reference_sync_frames{reference_sync};
    reference_sync_frames.step(0.0F);
    const Entity reference_box = named(reference.scene->registry(), "Box");

    REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);
    const Entity box = named(f.scene->registry(), "Box");
    const auto pose = [&] { return transform_bits(f.scene->registry().get<Transform>(box)); };
    const auto reference_pose = [&] {
        return transform_bits(reference.scene->registry().get<Transform>(reference_box));
    };

    CHECK_FALSE(session.step_once(f.scene, selection).stepped); // only while paused
    session.pause();
    CHECK(session.paused());
    const auto paused_pose = pose();
    CHECK_FALSE(session.advance(f.scene, selection, 0.25F).stepped);
    CHECK(pose() == paused_pose);
    CHECK(session.stats().ticks == 0);

    CHECK(session.step_once(f.scene, selection).stepped);
    CHECK(session.stats().ticks == 1);
    reference_sync_frames.step(kTick);
    CHECK(pose() == reference_pose());
    CHECK(pose() != paused_pose);

    session.resume();
    CHECK_FALSE(session.paused());
    CHECK(session.advance(f.scene, selection, 0.25F).stepped);
    CHECK(session.stats().ticks == 16);
    for (int i = 0; i < 15; ++i) {
        reference_sync_frames.step(kTick);
    }
    CHECK(pose() == reference_pose());
    REQUIRE(session.stop(f.scene, selection));
}

// A vegetation whose trees each stand in a tile of their own, so each is a Play body.
Entity add_scattered_trees(Scene& scene, std::size_t count) {
    aurore::world::PlantType tree;
    tree.name = "tree";
    tree.tree = true;
    aurore::world::Vegetation vegetation;
    vegetation.plant_types = {tree};
    vegetation.instances.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t column = i % 256;
        const std::size_t row = i / 256;
        vegetation.instances.push_back(aurore::world::PlantInstance{
            .plant_type = 0,
            .position = {static_cast<float>(column) * aurore::world::kTreeTileSize, 0.0F,
                         static_cast<float>(row) * aurore::world::kTreeTileSize},
            .yaw = 0.0F,
            .scale = 1.0F});
    }
    const Entity holder = add(scene, Transform{}, "Vegetation");
    scene.registry().emplace<aurore::world::Vegetation>(holder, std::move(vegetation));
    return holder;
}

TEST_CASE("Play is refused above the body limit and changes nothing", "[editor][play]") {
    auto scene = std::make_unique<Scene>();
    const Entity holder = add_scattered_trees(*scene, kMaxBodies + 1);
    SelectionState selection;
    PlaySession session;
    const Scene* authored_object = scene.get();
    const auto epoch = selection.scene_epoch();

    const auto refused = session.play(scene, selection, no_prepare);
    CHECK(refused.status == PlayStartStatus::TooManyBodies);
    CHECK(refused.bodies == kMaxBodies + 1);
    CHECK(refused.message.find("65537") != std::string::npos);
    CHECK_FALSE(session.playing());
    CHECK(scene.get() == authored_object);
    CHECK(selection.scene_epoch() == epoch);

    // At the limit Play starts.
    scene->registry().get<aurore::world::Vegetation>(holder).instances.pop_back();
    const auto started = session.play(scene, selection, no_prepare);
    CHECK(started.status == PlayStartStatus::Started);
    CHECK(started.bodies == kMaxBodies);
    REQUIRE(session.stop(scene, selection));
    CHECK(scene.get() == authored_object);
}

TEST_CASE("A backend failure during Play stops it and restores the authored scene",
          "[editor][play]") {
    auto scene = std::make_unique<Scene>();
    constexpr std::size_t authored_bodies = 1024;
    add_static_boxes(*scene, authored_bodies);
    SelectionState selection;
    PlaySession session;
    const Scene* authored_object = scene.get();
    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);

    // One body more than the headroom of the session's capacity fails at the next step.
    const std::size_t capacity = aurore::physics::settings_for_scene(authored_bodies, 0).max_bodies;
    add_static_boxes(*scene, capacity - authored_bodies);
    REQUIRE(session.advance(scene, selection, kTick).error.empty());
    add_static_boxes(*scene, 1);
    const auto failed = session.advance(scene, selection, kTick);
    CHECK_FALSE(failed.stepped);
    CHECK_FALSE(failed.error.empty());
    CHECK_FALSE(session.playing());
    CHECK(scene.get() == authored_object);
    CHECK(count_physics_bodies(scene->registry()).total == authored_bodies);

    // A refused Play start leaves nothing behind either.
    const auto throwing =
        session.play(scene, selection, [](Scene&) { throw std::runtime_error("prepare failed"); });
    CHECK(throwing.status == PlayStartStatus::Failed);
    CHECK(throwing.message.find("prepare failed") != std::string::npos);
    CHECK_FALSE(session.playing());
    CHECK(scene.get() == authored_object);
}

// ADR-0037 section 6, ADR-0045 Decision 3: each tile of stored trees is a Play body, made at Play
// start from the copy's vegetation and gone at Stop; the authored vegetation is untouched.
TEST_CASE("Play counts and creates the tree trunks and Stop restores the vegetation",
          "[editor][play][tree_collision]") {
    auto scene = std::make_unique<Scene>();
    aurore::world::Vegetation vegetation;
    aurore::world::PlantType fern;
    fern.name = "fern";
    aurore::world::PlantType tree;
    tree.name = "tree";
    tree.tree = true;
    tree.trunk = Collider{.center = {0.0F, 1.0F, 0.0F},
                          .shape = BoxShape{.half_extents = {0.25F, 1.0F, 0.25F}}};
    vegetation.plant_types = {fern, tree};
    for (int i = 0; i < 3; ++i) {
        const float x = static_cast<float>(i) * 3.0F;
        vegetation.instances.push_back(aurore::world::PlantInstance{
            .plant_type = 1, .position = {x, 100.0F, 0.0F}, .yaw = 0.3F, .scale = 1.1F});
        vegetation.instances.push_back(aurore::world::PlantInstance{
            .plant_type = 0, .position = {x, 100.0F, 1.0F}, .yaw = 0.0F, .scale = 1.0F});
    }
    const Entity holder = add(*scene, Transform{}, "Vegetation");
    scene->registry().emplace<aurore::world::Vegetation>(holder, vegetation);
    add_static_boxes(*scene, 2);
    CHECK(count_physics_bodies(scene->registry()).total == 2 + 1);

    SelectionState selection;
    PlaySession session;
    const Scene* authored_object = scene.get();
    const auto started = session.play(scene, selection, no_prepare);
    REQUIRE(started.status == PlayStartStatus::Started);
    CHECK(started.bodies == 2 + 1);
    CHECK(session.stats().bodies == 2 + 1);
    CHECK(session.advance(scene, selection, 0.25F).stepped);
    REQUIRE(session.stop(scene, selection));
    CHECK(scene.get() == authored_object);
    CHECK(scene->registry().get<aurore::world::Vegetation>(holder) == vegetation);
}

TEST_CASE("Play runs the prepare step on the copy only, and twice-Play is refused",
          "[editor][play]") {
    Fixture f = make_fixture();
    SelectionState selection;
    PlaySession session;
    int prepared = 0;
    Scene* prepared_scene = nullptr;
    const Scene* authored_object = f.scene.get();
    REQUIRE(session
                .play(f.scene, selection,
                      [&](Scene& copy) {
                          ++prepared;
                          prepared_scene = &copy;
                      })
                .status == PlayStartStatus::Started);
    CHECK(prepared == 1);
    CHECK(prepared_scene == f.scene.get());
    CHECK(prepared_scene != authored_object);
    CHECK(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::AlreadyPlaying);
    REQUIRE(session.stop(f.scene, selection));
    CHECK_FALSE(session.stop(f.scene, selection));
}

TEST_CASE("Play after a scene load restores the loaded scene", "[editor][play]") {
    Fixture f = make_fixture();
    ScopedFile file;
    REQUIRE(f.scene->save(file.path));

    auto slot = std::make_unique<Scene>();
    SelectionState selection;
    EditHistory history;
    REQUIRE(aurore::editor::load_scene_preserving_selection(slot, selection, history, file.path,
                                                            no_prepare));
    const Scene* loaded_object = slot.get();
    const auto before = record_scene(*slot);

    PlaySession session;
    REQUIRE(session.play(slot, selection, no_prepare).status == PlayStartStatus::Started);
    for (int i = 0; i < 4; ++i) {
        CHECK(session.advance(slot, selection, 0.25F).stepped);
    }
    REQUIRE(session.stop(slot, selection));
    CHECK(slot.get() == loaded_object);
    check_same_records(before, record_scene(*slot));
}

TEST_CASE("Repeated Play/Stop cycles behave identically and keep the authored history",
          "[editor][play]") {
    Fixture f = make_fixture();
    SelectionState selection;
    EditHistory history;
    // An authored edit before Play stays undoable after any number of cycles.
    const Entity created = history.create(*f.scene, selection, kNullEntity);
    REQUIRE(f.scene->registry().valid(created));
    const auto before = record_scene(*f.scene);

    PlaySession session;
    std::vector<std::uint32_t> first_cycle_pose;
    for (int cycle = 0; cycle < 3; ++cycle) {
        REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);
        for (int i = 0; i < 6; ++i) {
            CHECK(session.advance(f.scene, selection, 0.25F).stepped);
        }
        const auto pose =
            transform_bits(f.scene->registry().get<Transform>(named(f.scene->registry(), "Box")));
        if (cycle == 0) {
            first_cycle_pose = pose;
        } else {
            CHECK(pose == first_cycle_pose);
        }
        REQUIRE(session.stop(f.scene, selection));
        check_same_records(before, record_scene(*f.scene));
    }

    CHECK(history.can_undo());
    CHECK(history.undo(*f.scene, selection));
    CHECK_FALSE(f.scene->registry().valid(created));
}

// 0030:T001a (ADR-0027 section 5): Play runs on the simulation tick clock and hands each tick
// its own action snapshot.
TEST_CASE("Play hands each tick its action snapshot through the tick clock",
          "[editor][play][tick_clock]") {
    Fixture f = make_fixture();
    SelectionState selection;
    PlaySession session;
    REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);

    const aurore::input::ActionState jump_pressed{.move = {.x = 0.0F, .y = 1.0F},
                                                  .look = {.x = 5.0F, .y = 0.0F},
                                                  .jump = {.held = true, .pressed = true}};
    // Half a tick: no tick runs, the press waits.
    CHECK(session.advance(f.scene, selection, kTick / 2.0F, jump_pressed).stepped);
    CHECK(session.stats().ticks == 0);
    CHECK_FALSE(session.last_tick_actions().jump.pressed);

    // The next half tick completes one tick, which gets the press, the motion and the latest move.
    const aurore::input::ActionState held{
        .move = {.x = 0.0F, .y = 1.0F}, .look = {.x = 1.0F, .y = 0.0F}, .jump = {.held = true}};
    CHECK(session.advance(f.scene, selection, kTick / 2.0F, held).stepped);
    CHECK(session.stats().ticks == 1);
    CHECK(session.last_tick_actions().jump.pressed);
    CHECK(session.last_tick_actions().jump.held);
    CHECK(session.last_tick_actions().look.x == 6.0F);
    CHECK(session.last_tick_actions().move.y == 1.0F);

    // A Step while paused is one tick with its own snapshot; the press is not repeated.
    session.pause();
    CHECK(session.step_once(f.scene, selection, held).stepped);
    CHECK(session.stats().ticks == 2);
    CHECK_FALSE(session.last_tick_actions().jump.pressed);
    CHECK(session.last_tick_actions().jump.held);
    REQUIRE(session.stop(f.scene, selection));
    CHECK(session.stats().ticks == 2);
}

TEST_CASE("A Step while paused leaves the frames' remainder for after Resume",
          "[editor][play][tick_clock]") {
    Fixture f = make_fixture();
    SelectionState selection;
    PlaySession session;
    REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);
    CHECK(session.advance(f.scene, selection, kTick / 2.0F).stepped);
    CHECK(session.stats().ticks == 0);
    session.pause();
    CHECK(session.step_once(f.scene, selection).stepped);
    CHECK(session.stats().ticks == 1);
    session.resume();
    // The half tick from before the pause completes with this half tick.
    CHECK(session.advance(f.scene, selection, kTick / 2.0F).stepped);
    CHECK(session.stats().ticks == 2);
    REQUIRE(session.stop(f.scene, selection));
}

// 0031:T002 (ADR-0028 sections 3 and 4): the Play session's one character.
TEST_CASE("Play moves the character per tick from the snapshot; Pause, Step and Stop keep their "
          "contracts",
          "[editor][play][character]") {
    Fixture f = make_fixture();
    SelectionState selection;
    PlaySession session;
    const auto before = record_scene(*f.scene);
    ScopedFile saved_before;
    REQUIRE(f.scene->save(saved_before.path));
    CHECK(session.character_entity() == kNullEntity);

    REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);
    const Entity player = named(f.scene->registry(), "Player");
    REQUIRE(session.character_entity() == player);
    const auto feet = [&] { return f.scene->registry().get<Transform>(player).position; };
    for (int i = 0; i < 10; ++i) {
        CHECK(session.advance(f.scene, selection, kTick).stepped); // settles on the floor
    }
    const Vec3 start = feet();

    // Forward (yaw 0: -Z) at the component's 3 m/s for 30 ticks.
    aurore::input::ActionState forward;
    forward.move = {.x = 0.0F, .y = 1.0F};
    for (int i = 0; i < 30; ++i) {
        CHECK(session.advance(f.scene, selection, kTick, forward).stepped);
    }
    CHECK(session.stats().ticks == 40);
    CHECK(std::abs((feet().z - start.z) + 1.5F) < 0.05F);
    CHECK(std::abs(feet().x - start.x) < 1e-3F);

    // Pause freezes it whatever the input; Step advances exactly one tick.
    session.pause();
    const Vec3 paused = feet();
    CHECK_FALSE(session.advance(f.scene, selection, 0.25F, forward).stepped);
    CHECK(feet() == paused);
    CHECK(session.step_once(f.scene, selection, forward).stepped);
    CHECK(std::abs((feet().z - paused.z) + (3.0F * kTick)) < 1e-3F);
    session.resume();

    // Stop restores the authored scene exactly; the authored player never moved.
    REQUIRE(session.stop(f.scene, selection));
    CHECK(session.character_entity() == kNullEntity);
    check_same_records(before, record_scene(*f.scene));
    ScopedFile saved_after;
    REQUIRE(f.scene->save(saved_after.path));
    CHECK(saved_scene_text(saved_after.path) == saved_scene_text(saved_before.path));
    CHECK(file_text(saved_after.path).find("\"CharacterController\"") != std::string::npos);

    // A second Play spawns it again from the authored place.
    REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);
    const Entity again = named(f.scene->registry(), "Player");
    CHECK(session.character_entity() == again);
    CHECK(f.scene->registry().get<Transform>(again).position == Vec3{2.5F, 0.0F, 2.5F});
    REQUIRE(session.stop(f.scene, selection));
}

// 0031:T003 (ADR-0028 section 6): `move` is relative to the view's horizontal facing at Play start.
TEST_CASE("The reference yaw is the view's horizontal facing", "[editor][play][character]") {
    using aurore::editor::reference_yaw_from_view;
    using aurore::simulation::planar_move_direction;
    const auto forward_of = [](Vec3 view) {
        return planar_move_direction({.x = 0.0F, .y = 1.0F}, reference_yaw_from_view(view));
    };
    const auto near = [](Vec3 a, Vec3 b) { return glm::length(a - b) < 1e-5F; };

    // The editor's default view looks along -Z: yaw 0.
    CHECK(reference_yaw_from_view({0.0F, -0.3F, -1.0F}) == 0.0F);
    // Forward walks away from the viewer, on the ground, whatever the pitch and length.
    CHECK(near(forward_of({1.0F, 0.0F, 0.0F}), {1.0F, 0.0F, 0.0F}));
    CHECK(near(forward_of({0.0F, 0.5F, 4.0F}), {0.0F, 0.0F, 1.0F}));
    CHECK(near(forward_of({-2.0F, -5.0F, 0.0F}), {-1.0F, 0.0F, 0.0F}));
    const float d = std::sqrt(0.5F);
    CHECK(near(forward_of({3.0F, -1.0F, -3.0F}), {d, 0.0F, -d}));
    // Right stays right of forward (seen from above).
    const Vec3 right =
        planar_move_direction({.x = 1.0F, .y = 0.0F}, reference_yaw_from_view({1.0F, 0.0F, 0.0F}));
    CHECK(near(right, {0.0F, 0.0F, 1.0F}));
    // The editor's orbit view (target - eye at orbit yaw a) gives yaw a.
    for (const float a : {-2.5F, -0.4F, 0.0F, 1.0F, 3.0F}) {
        const Vec3 view =
            -Vec3{std::cos(0.32F) * std::sin(a), std::sin(0.32F), std::cos(0.32F) * std::cos(a)};
        CHECK(std::abs(reference_yaw_from_view(view) - a) < 1e-5F);
    }
    // No horizontal facing, or a non-finite one: 0.
    CHECK(reference_yaw_from_view({0.0F, -1.0F, 0.0F}) == 0.0F);
    CHECK(reference_yaw_from_view({0.0F, 0.0F, 0.0F}) == 0.0F);
    CHECK(reference_yaw_from_view({std::nanf(""), 0.0F, -1.0F}) == 0.0F);
}

TEST_CASE("Play keeps the reference yaw for the session and moves the character along it",
          "[editor][play][character]") {
    Fixture f = make_fixture();
    SelectionState selection;
    PlaySession session;
    const float quarter = std::numbers::pi_v<float> / 2.0F; // forward -X
    REQUIRE(session.play(f.scene, selection, no_prepare, quarter).status ==
            PlayStartStatus::Started);
    CHECK(session.reference_yaw() == quarter);
    const Entity player = named(f.scene->registry(), "Player");
    const auto feet = [&] { return f.scene->registry().get<Transform>(player).position; };
    for (int i = 0; i < 10; ++i) {
        CHECK(session.advance(f.scene, selection, kTick).stepped);
    }
    const Vec3 start = feet();
    aurore::input::ActionState forward;
    forward.move = {.x = 0.0F, .y = 1.0F};
    for (int i = 0; i < 20; ++i) { // 1 m at 3 m/s
        CHECK(session.advance(f.scene, selection, kTick, forward).stepped);
    }
    CHECK(std::abs((feet().x - start.x) + 1.0F) < 0.05F);
    CHECK(std::abs(feet().z - start.z) < 1e-3F);
    REQUIRE(session.stop(f.scene, selection));
    CHECK(session.reference_yaw() == 0.0F);

    // A later Play takes its own yaw (the default here).
    REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);
    CHECK(session.reference_yaw() == 0.0F);
    REQUIRE(session.stop(f.scene, selection));
}

TEST_CASE("A saved scene with a character loads it back and plays it",
          "[editor][play][character]") {
    Fixture f = make_fixture();
    ScopedFile file;
    REQUIRE(f.scene->save(file.path));
    auto loaded = std::make_unique<Scene>();
    REQUIRE(loaded->load(file.path));
    const Entity player = named(loaded->registry(), "Player");
    REQUIRE(loaded->registry().has<CharacterController>(player));
    CHECK(loaded->registry().get<CharacterController>(player) ==
          CharacterController{.walk_speed = 3.0F});

    SelectionState selection;
    PlaySession session;
    REQUIRE(session.play(loaded, selection, no_prepare).status == PlayStartStatus::Started);
    CHECK(session.character_entity() == named(loaded->registry(), "Player"));
    REQUIRE(session.stop(loaded, selection));
}

// 0032:T003 (ADR-0029 sections 4 and 5): the follow camera in the Play session.
TEST_CASE("Play hands the camera yaw to the character each tick and follows after the write-back",
          "[editor][play][camera]") {
    Fixture f = make_fixture();
    // Follow at once, so the pivot sits exactly on this tick's written-back feet.
    f.scene->registry().get<aurore::world::Camera>(f.player).follow_damping = 0.0F;
    SelectionState selection;
    PlaySession session;
    CHECK_FALSE(session.follow_camera(1.0F).has_value());
    CHECK(session.camera_system() == nullptr);
    REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);
    const Entity player = named(f.scene->registry(), "Player");
    const auto feet = [&] { return f.scene->registry().get<Transform>(player).position; };
    REQUIRE(session.camera_system() != nullptr);
    REQUIRE(session.camera_system()->active());
    CHECK(session.camera_system()->camera_entity() == player);
    for (int i = 0; i < 10; ++i) {
        CHECK(session.advance(f.scene, selection, kTick).stepped);
    }

    // One tick turning and walking: the turn applies before the character's velocity, so this
    // tick already walks along the new yaw; the camera then follows the new feet.
    const float sensitivity = aurore::world::Camera{}.sensitivity;
    aurore::input::ActionState turn_and_walk;
    turn_and_walk.move = {.x = 0.0F, .y = 1.0F};
    turn_and_walk.look = {.x = 200.0F, .y = 0.0F};
    const Vec3 before = feet();
    CHECK(session.advance(f.scene, selection, kTick, turn_and_walk).stepped);
    const float yaw = -200.0F * sensitivity;
    CHECK(std::abs(session.camera_system()->yaw() - yaw) < 1e-6F);
    CHECK(session.reference_yaw() == session.camera_system()->yaw());
    const Vec3 step = feet() - before;
    const Vec3 expected =
        aurore::simulation::planar_move_direction({.x = 0.0F, .y = 1.0F}, yaw) * (3.0F * kTick);
    CHECK(std::abs(step.x - expected.x) < 1e-3F);
    CHECK(std::abs(step.z - expected.z) < 1e-3F);
    CHECK(glm::length(session.camera_system()->pivot() - (feet() + Vec3{0.0F, 1.6F, 0.0F})) <
          1e-5F);

    // The follow camera is what the editor renders with, at the editor's aspect.
    const std::optional<aurore::core::Camera> view = session.follow_camera(2.0F);
    REQUIRE(view.has_value());
    CHECK(view->aspect == 2.0F);
    CHECK(glm::length(view->position - (session.camera_system()->pivot() -
                                        (aurore::simulation::camera_view_direction(
                                             yaw, session.camera_system()->pitch()) *
                                         session.camera_system()->boom()))) < 1e-5F);
    REQUIRE(session.stop(f.scene, selection));
    CHECK_FALSE(session.follow_camera(2.0F).has_value());
}

TEST_CASE("Without a camera or a character Play keeps the editor camera and M28's walking rule",
          "[editor][play][camera]") {
    SelectionState selection;
    PlaySession session;
    aurore::input::ActionState look_and_walk;
    look_and_walk.move = {.x = 0.0F, .y = 1.0F};
    look_and_walk.look = {.x = 300.0F, .y = -50.0F};

    // A character and no camera: no follow camera, and `look` never turns the walking direction.
    Fixture f = make_fixture();
    f.scene->registry().remove<aurore::world::Camera>(f.player);
    const float quarter = std::numbers::pi_v<float> / 2.0F;
    REQUIRE(session.play(f.scene, selection, no_prepare, quarter).status ==
            PlayStartStatus::Started);
    REQUIRE(session.camera_system() != nullptr);
    CHECK_FALSE(session.camera_system()->active());
    for (int i = 0; i < 20; ++i) {
        CHECK(session.advance(f.scene, selection, kTick, look_and_walk).stepped);
    }
    CHECK_FALSE(session.follow_camera(1.0F).has_value());
    CHECK(session.reference_yaw() == quarter);
    REQUIRE(session.stop(f.scene, selection));

    // A camera and no character: no follow camera either.
    Fixture g = make_fixture();
    g.scene->registry().remove<CharacterController>(g.player);
    REQUIRE(session.play(g.scene, selection, no_prepare).status == PlayStartStatus::Started);
    CHECK(session.character_entity() == kNullEntity);
    CHECK_FALSE(session.camera_system()->active());
    CHECK(session.advance(g.scene, selection, kTick, look_and_walk).stepped);
    CHECK_FALSE(session.follow_camera(1.0F).has_value());
    REQUIRE(session.stop(g.scene, selection));
}

TEST_CASE("A camera removed during Play hands the view back to the editor camera",
          "[editor][play][camera]") {
    Fixture f = make_fixture();
    SelectionState selection;
    PlaySession session;
    const auto before = record_scene(*f.scene);
    REQUIRE(session.play(f.scene, selection, no_prepare).status == PlayStartStatus::Started);
    const Entity player = named(f.scene->registry(), "Player");
    CHECK(session.advance(f.scene, selection, kTick).stepped);
    REQUIRE(session.follow_camera(1.0F).has_value());
    // A Play edit (discarded at Stop) removes the camera: the next tick drops it.
    f.scene->registry().remove<aurore::world::Camera>(player);
    CHECK(session.advance(f.scene, selection, kTick).stepped);
    CHECK_FALSE(session.follow_camera(1.0F).has_value());
    REQUIRE(session.stop(f.scene, selection));
    check_same_records(before, record_scene(*f.scene));
}
