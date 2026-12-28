// 0025:T006 (ADR-0058): the committed spotlight scene in the Sandbox project,
// `projects/Sandbox/Assets/Scenes/spotlight_scene.json`: a small yard at night in a thin fog, with
// a narrow beam that a pillar cuts, a wide lamp with a soft edge, and a lamp across the way of the
// character, whose shadow it casts in Play.
//
// The hidden case "[.][spotlight-scene-generate]" writes it; run it only to change the scene on
// purpose:
//   scripts/dev.sh build && build/macos-debug/tests/aurore_cpu_tests "[spotlight-scene-generate]"

#include <aurore/core/asset_id.hpp>
#include <aurore/core/math.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <glm/gtc/quaternion.hpp>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>

#include "../editor/builtin_assets.hpp"
#include "sandbox_character.hpp"
#include "sandbox_entity.hpp"

using aurore::core::AssetId;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::Name;
using aurore::ecs::Registry;
using aurore::scene_io::Scene;
using aurore::test::SandboxFamily;
using aurore::world::Light;
using aurore::world::LightType;
using aurore::world::Transform;

namespace {

namespace fs = std::filesystem;

// The Sandbox materials (their .meta.json ids).
const AssetId kRock = AssetId::from_string("fe3aaa9f-a6b6-4401-9be9-32906b1d41f6");
const AssetId kSteel = AssetId::from_string("3f87ed29-5970-4e9e-a866-3a89722eed49");

// Meters. The ground's top is y = 0; the player walks along -Z from its start.
constexpr float kYardHalfWidth = 9.0F;
constexpr float kYardNorth = -8.0F;
constexpr float kYardSouth = 8.0F;
constexpr float kWallHeight = 3.5F;
constexpr float kWallHalfThickness = 0.25F;
constexpr Vec3 kPlayerStart{0.0F, 0.0F, 5.0F};

fs::path scene_path() {
    return fs::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes" / "spotlight_scene.json";
}

Entity named(Registry& registry, const char* name) {
    for (auto [entity, value] : aurore::ecs::View<Name>(registry)) {
        if (value.value == name) {
            return entity;
        }
    }
    return aurore::ecs::kNullEntity;
}

Entity add(Registry& registry, const char* name, const Transform& transform) {
    const Entity entity = aurore::test::add_sandbox_entity(registry, SandboxFamily::Spotlight);
    registry.emplace<Transform>(entity, transform);
    registry.emplace<Name>(entity, Name{.value = name});
    return entity;
}

void add_box(Registry& registry, const char* name, Vec3 center, Vec3 half_extents,
             std::optional<AssetId> material) {
    const Entity entity =
        add(registry, name, Transform{.position = center, .scale = half_extents * 2.0F});
    registry.emplace<aurore::world::MeshRenderer>(
        entity, aurore::world::MeshRenderer{.mesh = aurore::editor::builtin_cube_id()});
    if (material) {
        registry.emplace<aurore::world::MaterialRef>(
            entity, aurore::world::MaterialRef{.material = *material});
    }
    registry.emplace<aurore::world::RigidBody>(
        entity, aurore::world::RigidBody{.motion_type = aurore::physics::MotionType::Static});
    registry.emplace<aurore::world::Collider>(
        entity,
        aurore::world::Collider{.shape = aurore::physics::BoxShape{.half_extents = half_extents}});
}

void add_light(Registry& registry, const char* name, Vec3 from, Vec3 to, const Light& light) {
    const Entity entity = add(
        registry, name,
        Transform{.position = from,
                  .rotation = glm::quatLookAt(glm::normalize(to - from), Vec3{0.0F, 1.0F, 0.0F})});
    registry.emplace<Light>(entity, light);
}

void add_spot(Registry& registry, const char* name, Vec3 from, Vec3 to, Light light) {
    light.type = LightType::Spot;
    light.cast_shadows = true;
    add_light(registry, name, from, to, light);
}

void build_spotlight_scene(Scene& scene) {
    // A new spot (default_light) lights the ground well at this exposure.
    scene.set_exposure({.ev100 = 12.0F});
    scene.set_sky(aurore::world::SkySettings{});
    scene.set_fog(aurore::world::FogSettings{.density = 0.03F,
                                             .base_height = 0.0F,
                                             .height_falloff = 0.08F,
                                             .anisotropy = 0.4F,
                                             .noise_strength = 0.3F,
                                             .noise_scale = 6.0F,
                                             .volumetric_distance = 64.0F});
    Registry& registry = scene.registry();
    // Plain, so that the edges of the lights show.
    add_box(registry, "Ground", {0.0F, -0.25F, 0.0F}, {kYardHalfWidth, 0.25F, kYardSouth},
            std::nullopt);
    add_box(registry, "North Wall", {0.0F, kWallHeight / 2.0F, kYardNorth - kWallHalfThickness},
            {kYardHalfWidth, kWallHeight / 2.0F, kWallHalfThickness}, kRock);
    add_box(registry, "West Wall", {-kYardHalfWidth - kWallHalfThickness, kWallHeight / 2.0F, 0.0F},
            {kWallHalfThickness, kWallHeight / 2.0F, kYardSouth}, kRock);
    for (const float x : {1.5F, 4.0F, 6.5F}) {
        add_box(registry, "Pillar", {x, 1.6F, -3.0F}, {0.25F, 1.6F, 0.25F}, kRock);
    }
    add_box(registry, "Block", {-6.0F, 0.45F, -5.2F}, {0.45F, 0.45F, 0.45F}, kSteel);
    add_box(registry, "Low Block", {-4.6F, 0.25F, -5.8F}, {0.5F, 0.25F, 0.5F}, kSteel);

    // The moon: a dim sun, which also gives the sky its dark blue.
    add_light(
        registry, "Moon", {0.0F, 8.0F, 0.0F}, {2.0F, 0.0F, -4.0F},
        Light{.type = LightType::Directional, .color = {0.6F, 0.75F, 1.0F}, .intensity = 1500.0F});
    // From behind the pillars, across the yard: the middle pillar splits it.
    add_spot(registry, "Narrow Beam", {7.0F, 3.2F, -7.0F}, {-1.0F, 0.0F, 1.0F},
             Light{.color = {1.0F, 0.85F, 0.6F},
                   .intensity = 900000.0F,
                   .range = 20.0F,
                   .inner_angle_degrees = 12.0F,
                   .outer_angle_degrees = 16.0F,
                   .fog_strength = 2.0F});
    // Over the blocks: a pool with a soft edge on the ground and the wall.
    add_spot(registry, "Soft Lamp", {-5.4F, 3.4F, -4.6F}, {-5.4F, 0.0F, -5.6F},
             Light{.color = {0.55F, 0.8F, 1.0F},
                   .intensity = 200000.0F,
                   .range = 10.0F,
                   .inner_angle_degrees = 10.0F,
                   .outer_angle_degrees = 90.0F});
    // Across the way of the character.
    add_spot(registry, "Walk Lamp", {-3.6F, 3.4F, 1.5F}, {0.6F, 0.0F, 1.5F},
             Light{.color = {1.0F, 0.95F, 0.85F},
                   .intensity = 350000.0F,
                   .range = 12.0F,
                   .inner_angle_degrees = 30.0F,
                   .outer_angle_degrees = 42.0F});

    const Entity player = add(registry, "Player", Transform{.position = kPlayerStart});
    registry.emplace<aurore::world::CharacterController>(player);
    aurore::test::add_mannequin(scene, player, SandboxFamily::Spotlight);
    const Entity camera =
        add(registry, "Follow Camera", Transform{.position = {0.0F, 3.0F, kPlayerStart.z + 5.0F}});
    registry.emplace<aurore::world::Camera>(camera);
}

// The bytes of a text file without its CRs (Scene::save writes CRLF on Windows).
std::string text_of(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::erase(bytes, '\r');
    return bytes;
}

} // namespace

TEST_CASE("Write the spotlight scene", "[.][spotlight-scene-generate]") {
    Scene scene;
    build_spotlight_scene(scene);
    REQUIRE(scene.save(scene_path()));
}

TEST_CASE("The spotlight scene is reproducible byte for byte (line endings aside)",
          "[lighting][spotlight-scene]") {
    const fs::path generated = fs::temp_directory_path() / "aurore_spotlight_scene_test.json";
    Scene scene;
    build_spotlight_scene(scene);
    REQUIRE(scene.save(generated));
    CHECK(text_of(generated) == text_of(scene_path()));
    std::error_code ignored;
    fs::remove(generated, ignored);
}

TEST_CASE("The committed spotlight scene has three spots with shadows and a character",
          "[lighting][spotlight-scene]") {
    Scene scene;
    REQUIRE(scene.load(scene_path()));
    Registry& registry = scene.registry();
    std::size_t spots = 0;
    for (auto [entity, light] : aurore::ecs::View<Light>(registry)) {
        static_cast<void>(entity);
        if (light.type == LightType::Spot) {
            CHECK(light.cast_shadows);
            ++spots;
        }
    }
    CHECK(spots == 3);
    CHECK(scene.fog().has_value());
    const Entity player = named(registry, "Player");
    REQUIRE(registry.valid(player));
    CHECK(registry.get<aurore::world::CharacterController>(player) ==
          aurore::test::mannequin_controller());
    CHECK(registry.valid(named(registry, "Follow Camera")));
}
