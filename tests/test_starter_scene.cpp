// 0033:T001a (ADR-0030 sections 1, 3 and 8): the committed starter scene in the Sandbox project,
// `projects/Sandbox/Assets/Scenes/starter_scene.json`, played through the editor's Play session on
// the real physics backend. A walled, wood-floored courtyard under the Kloppenheim sky with a sun;
// a stair and a ramp up to a steel platform, rock blocks and an arch from the built-in cube with
// the Sandbox materials; the four Poly Haven props (three of the crates are light dynamic bodies
// the character pushes); one `sphere.glb` sphere with the Rock material and the NormalTangentTest
// panel as a wall plaque; one player (with the blocky body of 0034:T001, ADR-0031) and one follow
// camera with the components' defaults. Every
// drawn root has a static box or sphere collider of its drawn size (ADR-0025 shapes; the barrel
// and bench are bounded by boxes). The character course is a separate scene and is unchanged.
//
// The hidden case "[.][starter-generate]" writes the file from build_starter() below, reading the
// imported meshes' bounds from the project; run it only to change the scene on purpose:
//   build\msvc-debug\tests\aurore_cpu_tests.exe "[starter-generate]"
// The other cases load the committed file, so they test what File > Load opens in the editor.

#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/physics/physics_backend.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/camera_eligibility.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/environment_settings.hpp>
#include <aurore/world/fog_settings.hpp>
#include <aurore/world/hierarchy_components.hpp>
#include <aurore/world/physics_eligibility.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <glm/gtc/quaternion.hpp>
#include <iterator>
#include <memory>
#include <numbers>
#include <string>
#include <system_error>
#include <unordered_set>
#include <utility>

#include "../editor/builtin_assets.hpp"
#include "../editor/play_session.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "counting_device.hpp"
#include "sandbox_entity.hpp"

using aurore::assets::MeshBounds;
using aurore::assets::ResolveStatus;
using aurore::core::AssetId;
using aurore::core::Vec3;
using aurore::editor::SceneAssets;
using Quat = glm::quat;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Name;
using aurore::ecs::Registry;
using aurore::editor::PlaySession;
using aurore::editor::PlayStartStatus;
using aurore::editor::SelectionState;
using aurore::input::ActionState;
using aurore::physics::BoxShape;
using aurore::physics::MotionType;
using aurore::physics::SphereShape;
using aurore::scene_io::Scene;
using aurore::test::CountingDevice;
using aurore::world::CharacterController;
using aurore::world::Collider;
using aurore::world::EnvironmentSettings;
using aurore::world::Light;
using aurore::world::LightType;
using aurore::world::MaterialRef;
using aurore::world::MeshRenderer;
using aurore::world::RigidBody;
using aurore::world::Transform;

namespace {

constexpr float kTick = 1.0F / 60.0F;
constexpr float kDegrees = std::numbers::pi_v<float> / 180.0F;
const Quat kIdentity{1.0F, 0.0F, 0.0F, 0.0F};

// The Sandbox materials, sky and imported assets (their .meta.json ids).
const AssetId kWoodFloor = AssetId::from_string("ac47e271-1b7f-4ae1-8965-7b06bab79107");
const AssetId kRock = AssetId::from_string("fe3aaa9f-a6b6-4401-9be9-32906b1d41f6");
const AssetId kSteel = AssetId::from_string("3f87ed29-5970-4e9e-a866-3a89722eed49");
const AssetId kSky = AssetId::from_string("0c6c6308-3ec2-407c-bb45-135d0b9d0c03");
const AssetId kSphereMesh = AssetId::from_string("bccf2b88-8a2d-4ac3-a426-39bbf26d7a7d");
const AssetId kPlaqueMesh = AssetId::from_string("135f7981-a532-4414-a384-67381128404f");
const AssetId kPlaqueMaterial = AssetId::from_string("442f3110-3d52-47ca-9b48-dcdf617a40ed");

// One Poly Haven prop (0033:T001): its mesh and material ids.
struct PropAsset {
    AssetId mesh;
    AssetId material;
};
const PropAsset kCrateAsset{AssetId::from_string("d55def23-b03d-4609-beec-7eb717c22178"),
                            AssetId::from_string("b222550d-5d32-4703-9203-5b15cf20f0b7")};
const PropAsset kBarrelAsset{AssetId::from_string("2f239616-ed7a-49b4-8e38-2a1c1fe74d21"),
                             AssetId::from_string("c53997a3-96fc-407e-8623-958dd3966455")};
const PropAsset kBarrierAsset{AssetId::from_string("193d8b85-0233-4534-810c-a7aed755da12"),
                              AssetId::from_string("791719ac-56dd-4073-a015-48c476e50fcc")};
const PropAsset kBenchAsset{AssetId::from_string("75c51411-d055-4174-8823-9f22d0db7a4c"),
                            AssetId::from_string("56781b49-bacd-461c-bf55-ec7165043879")};

// The layout, in meters. The courtyard's floor top is y = 0 over x, z in [-12, 12], closed by 3 m
// walls whose inner faces are at x, z = +-12. The player starts in the south half facing -Z (the
// editor's default view). North-west: the steel platform (top y = 2, x in [-10, -4], z in
// [-10.5, -5.5]), reached by a stair from the south (0.25 m risers) and a 25 degree ramp from the
// east. North-east: the arch. East: the crates, the rock blocks and the plaque on the east wall.
// West: the sphere, the barrier and the barrel. South-east: the bench.
constexpr float kHalfCourt = 12.0F;
constexpr float kWallHeight = 3.0F;
constexpr float kWallHalfThickness = 0.25F;
constexpr Vec3 kPlayerStart{0.0F, 0.0F, 6.0F};
constexpr float kPlatformTop = 2.0F;
constexpr float kPlatformMinX = -10.0F;
constexpr float kPlatformMaxX = -4.0F;
constexpr float kPlatformMinZ = -10.5F;
constexpr float kPlatformMaxZ = -5.5F;
constexpr float kStairMinX = -10.0F; // the stair's width: x in [-10, -8]
constexpr float kStairMaxX = -8.0F;
constexpr int kStairSteps = 7;        // 0.25 m to 1.75 m, then the platform's 2 m
constexpr float kStairRiser = 0.25F;  // under the default 0.3 m step height
constexpr float kStairTread = 0.4F;   // each step's depth along -Z
constexpr float kRampDegrees = 25.0F; // under the default 45 degree slope limit
constexpr float kRampMinZ = -9.0F;    // the ramp's width: z in [-9, -7]
constexpr float kRampMaxZ = -7.0F;
constexpr float kRampHalfThickness = 0.25F;
constexpr float kArchX = 6.0F; // the opening: x in [4.6, 7.4], 3 m high, along Z
constexpr float kArchZ = -8.0F;
constexpr float kArchHalfOpening = 1.4F;
constexpr float kArchHeight = 3.0F;
constexpr Vec3 kCrateStarts[] = {{3.0F, 0.0F, 3.0F}, {5.0F, 0.0F, 2.0F}, {7.0F, 0.0F, 3.0F}};
constexpr float kCrateMass = 5.0F; // light: under push_strength / g (ADR-0028)
constexpr Vec3 kBarrierPosition{-4.0F, 0.0F, 1.0F};
constexpr Vec3 kBarrelPosition{-8.0F, 0.0F, 2.0F};
constexpr Vec3 kBenchPosition{7.0F, 0.0F, 9.5F};
constexpr Vec3 kSphereCenter{-6.0F, 0.6F, -2.0F};
constexpr float kSphereRadius = 0.6F;
constexpr float kPlaqueCenterY = 1.6F; // on the east wall's inner face, facing -X
constexpr float kPlaqueZ = -2.0F;

// The player's blocky body (0034:T001, ADR-0031 sections 1 and 2): three built-in cubes, children
// of the player, inside the default capsule's bounding cylinder (radius 0.3 m, from the feet at the
// player's origin up to 1.8 m), the visor on the head's front (local -Z, forward at yaw 0). No
// collider: the body is drawn only. The torso and head draw with the session default material and
// the editor's default tint; the visor with the Sandbox Steel material.
struct BodyPart {
    const char* name;
    Vec3 center;
    Vec3 half_extents;
    bool steel;
};
constexpr BodyPart kBodyParts[] = {
    {.name = "Torso",
     .center = {0.0F, 0.7F, 0.0F},
     .half_extents = {0.2F, 0.7F, 0.12F},
     .steel = false},
    {.name = "Head",
     .center = {0.0F, 1.6F, 0.0F},
     .half_extents = {0.15F, 0.15F, 0.15F},
     .steel = false},
    {.name = "Visor",
     .center = {0.0F, 1.62F, -0.165F},
     .half_extents = {0.1F, 0.04F, 0.025F},
     .steel = true},
};

Entity add_named(Scene& scene, const char* name, const Transform& transform) {
    Registry& registry = scene.registry();
    const Entity entity =
        aurore::test::add_sandbox_entity(registry, aurore::test::SandboxFamily::Starter);
    registry.emplace<Transform>(entity, transform);
    registry.emplace<Name>(entity, Name{.value = name});
    return entity;
}

void add_static_body(Registry& registry, Entity entity, Collider collider,
                     RigidBody body = RigidBody{.motion_type = MotionType::Static}) {
    registry.emplace<RigidBody>(entity, body);
    registry.emplace<Collider>(entity, collider);
}

// A box drawn by the built-in unit cube scaled to it, with a static box collider of the same size.
Entity add_box(Scene& scene, const char* name, Vec3 center, Vec3 half_extents, AssetId material,
               Quat rotation = kIdentity) {
    const Entity entity = add_named(
        scene, name,
        Transform{.position = center, .rotation = rotation, .scale = half_extents * 2.0F});
    Registry& registry = scene.registry();
    registry.emplace<MeshRenderer>(entity, MeshRenderer{.mesh = aurore::editor::builtin_cube_id()});
    registry.emplace<MaterialRef>(entity, MaterialRef{.material = material});
    add_static_body(registry, entity, Collider{.shape = BoxShape{.half_extents = half_extents}});
    return entity;
}

// A slab whose top rises toward -X by `degrees` from floor level at x = near_x to `rise` meters,
// z in [min_z, max_z]. Rotating about +Z by -angle maps the local top near edge (L, t, 0) to
// (L cos + t sin, -L sin + t cos, 0) from the centre, and the far one to height 2 L sin.
void add_ramp(Scene& scene, const char* name, float near_x, float rise, float degrees, float min_z,
              float max_z) {
    const float angle = degrees * kDegrees;
    const float sine = std::sin(angle);
    const float cosine = std::cos(angle);
    const float half_length = rise / (2.0F * sine);
    const Vec3 center{near_x - (half_length * cosine) - (kRampHalfThickness * sine),
                      (half_length * sine) - (kRampHalfThickness * cosine), (min_z + max_z) / 2.0F};
    static_cast<void>(add_box(scene, name, center,
                              {half_length, kRampHalfThickness, (max_z - min_z) / 2.0F}, kRock,
                              glm::angleAxis(-angle, Vec3{0.0F, 0.0F, 1.0F})));
}

// The imported meshes' facts the generator needs, read from the project's assets.
struct ImportedFacts {
    MeshBounds crate_body;
    MeshBounds crate_lid; // in the lid's own space; its node sits kCrateLidOffset above the body
    std::uint32_t crate_lid_first_index = 0;
    MeshBounds barrel;
    MeshBounds barrier;
    MeshBounds bench;
    MeshBounds sphere; // the first sub-mesh, the one the editor's demo scene draws
    MeshBounds plaque;
};

ImportedFacts read_imported_facts() {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());
    const auto first_bounds = [&](AssetId id) {
        REQUIRE(manager.resolve(id).status == ResolveStatus::Loaded);
        const aurore::assets::MeshAsset* mesh = manager.find(id);
        REQUIRE(mesh != nullptr);
        REQUIRE(!mesh->sub_meshes.empty());
        REQUIRE(mesh->sub_meshes[0].bounds.valid);
        return mesh->sub_meshes[0].bounds;
    };
    ImportedFacts facts;
    facts.crate_body = first_bounds(kCrateAsset.mesh);
    const aurore::assets::MeshAsset* crate = manager.find(kCrateAsset.mesh);
    REQUIRE(crate->sub_meshes.size() == 2);
    facts.crate_lid = crate->sub_meshes[1].bounds;
    facts.crate_lid_first_index = crate->sub_meshes[1].first_index;
    facts.barrel = first_bounds(kBarrelAsset.mesh);
    facts.barrier = first_bounds(kBarrierAsset.mesh);
    facts.bench = first_bounds(kBenchAsset.mesh);
    facts.sphere = first_bounds(kSphereMesh);
    facts.plaque = first_bounds(kPlaqueMesh);
    return facts;
}

// The crate's lid node (wooden_crate_02_1k.gltf node 1), above the body node at the origin.
constexpr Vec3 kCrateLidOffset{0.000183F, 0.420502F, -0.000178F};

// A prop root: draws `mesh` (its first sub-mesh) with its material, lifted so the drawn bounds'
// bottom rests on y = position.y, with a box collider bounding `bounds` (in the root's space).
Entity add_prop(Scene& scene, const char* name, Vec3 position, float yaw_degrees,
                const PropAsset& asset, const MeshBounds& drawn, const MeshBounds& bounds,
                RigidBody body = RigidBody{.motion_type = MotionType::Static}) {
    const Entity entity = add_named(
        scene, name,
        Transform{.position = position + Vec3{0.0F, -drawn.min.y, 0.0F},
                  .rotation = glm::angleAxis(yaw_degrees * kDegrees, Vec3{0.0F, 1.0F, 0.0F})});
    Registry& registry = scene.registry();
    registry.emplace<MeshRenderer>(entity, MeshRenderer{.mesh = asset.mesh, .first_index = 0});
    registry.emplace<MaterialRef>(entity, MaterialRef{.material = asset.material});
    add_static_body(registry, entity,
                    Collider{.center = (bounds.min + bounds.max) / 2.0F,
                             .shape = BoxShape{.half_extents = (bounds.max - bounds.min) / 2.0F}},
                    body);
    return entity;
}

Entity add_crate(Scene& scene, const char* name, Vec3 position, float yaw_degrees,
                 const ImportedFacts& facts) {
    // The whole crate's bounds: the body and the lid at its node offset.
    const MeshBounds bounds{
        .min = glm::min(facts.crate_body.min, facts.crate_lid.min + kCrateLidOffset),
        .max = glm::max(facts.crate_body.max, facts.crate_lid.max + kCrateLidOffset),
        .valid = true};
    const Entity crate = add_prop(
        scene, name, position, yaw_degrees, kCrateAsset, facts.crate_body, bounds,
        RigidBody{.motion_type = MotionType::Dynamic, .mass = kCrateMass, .friction = 0.5F});
    // The lid, as the editor's import places it: the model's second node, drawing the second
    // sub-mesh. Children follow their root in Play (only roots move, ADR-0013).
    const Entity lid = add_named(scene, "Lid", Transform{.position = kCrateLidOffset});
    scene.registry().emplace<MeshRenderer>(
        lid, MeshRenderer{.mesh = kCrateAsset.mesh, .first_index = facts.crate_lid_first_index});
    scene.registry().emplace<MaterialRef>(lid, MaterialRef{.material = kCrateAsset.material});
    scene.set_parent(lid, crate);
    return crate;
}

void build_starter(Scene& scene, const ImportedFacts& facts) {
    Registry& registry = scene.registry();
    scene.set_environment(EnvironmentSettings{
        .asset = kSky,
        .intensity = aurore::core::kRelativeIntensityScale, // cd/m2 per unit (ADR-0033 section 5)
        .yaw_degrees = 0.0F,
        .visible = true});

    // The courtyard: the floor and its four walls.
    static_cast<void>(add_box(
        scene, "Floor", {0.0F, -0.25F, 0.0F},
        {kHalfCourt + (2.0F * kWallHalfThickness), 0.25F, kHalfCourt + (2.0F * kWallHalfThickness)},
        kWoodFloor));
    const float wall_offset = kHalfCourt + kWallHalfThickness;
    const float wall_half_length = kHalfCourt + (2.0F * kWallHalfThickness);
    const float wall_mid_y = kWallHeight / 2.0F;
    static_cast<void>(add_box(scene, "North Wall", {0.0F, wall_mid_y, -wall_offset},
                              {wall_half_length, wall_mid_y, kWallHalfThickness}, kRock));
    static_cast<void>(add_box(scene, "South Wall", {0.0F, wall_mid_y, wall_offset},
                              {wall_half_length, wall_mid_y, kWallHalfThickness}, kRock));
    static_cast<void>(add_box(scene, "West Wall", {-wall_offset, wall_mid_y, 0.0F},
                              {kWallHalfThickness, wall_mid_y, kHalfCourt}, kRock));
    static_cast<void>(add_box(scene, "East Wall", {wall_offset, wall_mid_y, 0.0F},
                              {kWallHalfThickness, wall_mid_y, kHalfCourt}, kRock));

    // The steel platform, its stair from the south and its ramp from the east.
    static_cast<void>(add_box(scene, "Platform",
                              {(kPlatformMinX + kPlatformMaxX) / 2.0F, kPlatformTop / 2.0F,
                               (kPlatformMinZ + kPlatformMaxZ) / 2.0F},
                              {(kPlatformMaxX - kPlatformMinX) / 2.0F, kPlatformTop / 2.0F,
                               (kPlatformMaxZ - kPlatformMinZ) / 2.0F},
                              kSteel));
    for (int step = 1; step <= kStairSteps; ++step) {
        // Each step is a solid block from its front edge back to the platform's face.
        const float top = kStairRiser * static_cast<float>(step);
        const float front_z =
            kPlatformMaxZ + (kStairTread * static_cast<float>(kStairSteps + 1 - step));
        const std::string name = "Stair " + std::to_string(step);
        static_cast<void>(add_box(
            scene, name.c_str(),
            {(kStairMinX + kStairMaxX) / 2.0F, top / 2.0F, (front_z + kPlatformMaxZ) / 2.0F},
            {(kStairMaxX - kStairMinX) / 2.0F, top / 2.0F, (front_z - kPlatformMaxZ) / 2.0F},
            kRock));
    }
    const float ramp_run = kPlatformTop / std::tan(kRampDegrees * kDegrees); // about 4.29 m
    add_ramp(scene, "Ramp", kPlatformMaxX + ramp_run, kPlatformTop, kRampDegrees, kRampMinZ,
             kRampMaxZ);

    // The arch: two pillars and a lintel, open along Z.
    const float pillar_half = 0.4F;
    for (const float side : {-1.0F, 1.0F}) {
        static_cast<void>(add_box(
            scene, side < 0.0F ? "Arch West Pillar" : "Arch East Pillar",
            {kArchX + (side * (kArchHalfOpening + pillar_half)), kArchHeight / 2.0F, kArchZ},
            {pillar_half, kArchHeight / 2.0F, pillar_half}, kRock));
    }
    static_cast<void>(add_box(scene, "Arch Lintel", {kArchX, kArchHeight + 0.25F, kArchZ},
                              {kArchHalfOpening + (2.0F * pillar_half), 0.25F, 0.6F}, kRock));

    // Rock blocks.
    static_cast<void>(
        add_box(scene, "Rock Block", {9.0F, 0.5F, -3.0F}, {0.75F, 0.5F, 0.75F}, kRock));
    static_cast<void>(add_box(scene, "Tall Rock Block", {10.0F, 0.9F, -5.0F}, {0.8F, 0.9F, 0.8F},
                              kRock, glm::angleAxis(20.0F * kDegrees, Vec3{0.0F, 1.0F, 0.0F})));
    static_cast<void>(
        add_box(scene, "Low Rock Block", {-1.0F, 0.15F, -4.0F}, {1.0F, 0.15F, 0.6F}, kRock));

    // The four Poly Haven props: three pushable crates, the barrier, the barrel and the bench.
    int crate_number = 0;
    for (const Vec3& start : kCrateStarts) {
        const std::string name = "Crate " + std::to_string(++crate_number);
        static_cast<void>(add_crate(scene, name.c_str(), start,
                                    15.0F * static_cast<float>(crate_number - 2), facts));
    }
    static_cast<void>(add_prop(scene, "Road Barrier", kBarrierPosition, 90.0F, kBarrierAsset,
                               facts.barrier, facts.barrier));
    static_cast<void>(
        add_prop(scene, "Barrel", kBarrelPosition, 0.0F, kBarrelAsset, facts.barrel, facts.barrel));
    static_cast<void>(
        add_prop(scene, "Bench", kBenchPosition, 180.0F, kBenchAsset, facts.bench, facts.bench));

    // The `sphere.glb` sphere (its first sub-mesh, as the editor's demo draws it) scaled to
    // kSphereRadius, with the Rock material and a sphere collider of the drawn size.
    const Vec3 sphere_extent = facts.sphere.max - facts.sphere.min;
    const float sphere_scale = (2.0F * kSphereRadius) / sphere_extent.y;
    const Vec3 sphere_mid = (facts.sphere.min + facts.sphere.max) / 2.0F;
    const Entity sphere =
        add_named(scene, "Rock Sphere",
                  Transform{.position = kSphereCenter - (sphere_mid * sphere_scale),
                            .scale = {sphere_scale, sphere_scale, sphere_scale}});
    registry.emplace<MeshRenderer>(sphere, MeshRenderer{.mesh = kSphereMesh, .first_index = 0});
    registry.emplace<MaterialRef>(sphere, MaterialRef{.material = kRock});
    add_static_body(registry, sphere,
                    Collider{.center = sphere_mid * sphere_scale,
                             .shape = SphereShape{.radius = kSphereRadius}});

    // The NormalTangentTest panel as a plaque on the east wall's inner face, facing -X (its mesh
    // faces +Z; a -90 degree yaw turns +Z to -X), its back on the wall. A thin static box bounds
    // it.
    const MeshBounds& plaque = facts.plaque;
    const Vec3 plaque_mid = (plaque.min + plaque.max) / 2.0F;
    const Entity plaque_root = add_named(
        scene, "Plaque",
        Transform{.position = {kHalfCourt + plaque.min.z, kPlaqueCenterY - plaque_mid.y, kPlaqueZ},
                  .rotation = glm::angleAxis(-90.0F * kDegrees, Vec3{0.0F, 1.0F, 0.0F})});
    add_static_body(registry, plaque_root,
                    Collider{.center = plaque_mid,
                             .shape = BoxShape{.half_extents = (plaque.max - plaque.min) / 2.0F}});
    const Entity plaque_mesh = add_named(scene, "NormalTangentTest_low", Transform{});
    registry.emplace<MeshRenderer>(plaque_mesh,
                                   MeshRenderer{.mesh = kPlaqueMesh, .first_index = 0});
    registry.emplace<MaterialRef>(plaque_mesh, MaterialRef{.material = kPlaqueMaterial});
    scene.set_parent(plaque_mesh, plaque_root);

    // The sun (the editor's default directional light).
    const Entity sun =
        add_named(scene, "Sun",
                  Transform{.position = {-2.0F, 6.0F, 2.0F},
                            .rotation = glm::quatLookAt(glm::normalize(Vec3{-0.4F, -0.8F, -0.45F}),
                                                        Vec3{0.0F, 1.0F, 0.0F})});
    registry.emplace<Light>(sun, aurore::world::default_light(LightType::Directional));

    // The player and the follow camera: the components' defaults.
    const Entity player = add_named(scene, "Player", Transform{.position = kPlayerStart});
    registry.emplace<CharacterController>(player, CharacterController{});
    for (const BodyPart& part : kBodyParts) {
        const Entity box =
            add_named(scene, part.name,
                      Transform{.position = part.center, .scale = part.half_extents * 2.0F});
        registry.emplace<MeshRenderer>(box,
                                       MeshRenderer{.mesh = aurore::editor::builtin_cube_id()});
        if (part.steel) {
            registry.emplace<MaterialRef>(box, MaterialRef{.material = kSteel});
        }
        scene.set_parent(box, player);
    }
    const Entity camera = add_named(scene, "Follow Camera",
                                    Transform{.position = kPlayerStart + Vec3{0.0F, 3.0F, 5.0F}});
    registry.emplace<aurore::world::Camera>(camera, aurore::world::Camera{});
}

std::filesystem::path starter_path() {
    return std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes" /
           "starter_scene.json";
}

Entity named(Registry& registry, const std::string& name) {
    for (auto [entity, value] : aurore::ecs::View<Name>(registry)) {
        if (value.value == name) {
            return entity;
        }
    }
    return kNullEntity;
}
// The sky scene (ADR-0033 section 7, 0035:T003): the starter layout under the computed sky with
// physical light instead of the HDR image. The sun keeps the starter's direction (about 53 degrees
// up) with a white top-of-atmosphere illuminance (the atmosphere colours what reaches the
// scene), Earth's atmosphere over a grey ground, at the sunny-day exposure.
constexpr float kSkySunIlluminance = 100000.0F; // lux
constexpr aurore::world::SkySettings kSkySceneSky{.aerosol_density = 1.0F,
                                                  .ground_albedo = {0.3F, 0.3F, 0.3F}};
constexpr float kSkySceneEv100 = 15.0F;

void build_sky_scene(Scene& scene, const ImportedFacts& facts) {
    build_starter(scene, facts);
    scene.set_environment(std::nullopt);
    scene.set_sky(kSkySceneSky);
    scene.set_exposure({.ev100 = kSkySceneEv100});
    Registry& registry = scene.registry();
    Light& sun = registry.get<Light>(named(registry, "Sun"));
    sun.color = {1.0F, 1.0F, 1.0F};
    sun.intensity = kSkySunIlluminance;
}

std::filesystem::path sky_scene_path() {
    return std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes" /
           "sky_scene.json";
}

// The fog scene (ADR-0034 section 8, 0036:T003): the sky scene's courtyard in a height fog, the
// sun low in the south-south-east so its light crosses the arch's opening northward (the pillars,
// the lintel and the walls cast shafts into the fog), and two point lights glowing in it, at an
// exposure for the low sun.
constexpr Vec3 kFogSunDirection{-0.25F, -0.22F, -0.94F}; // where the light travels (about 13 deg)
constexpr float kFogSceneEv100 = 12.0F;
constexpr aurore::world::FogSettings kFogSceneFog{.density = 0.04F,
                                                  .base_height = 0.0F,
                                                  .height_falloff = 0.15F,
                                                  .albedo = {1.0F, 1.0F, 1.0F},
                                                  .anisotropy = 0.6F,
                                                  .noise_strength = 0.4F,
                                                  .noise_scale = 8.0F,
                                                  .volumetric_distance = 128.0F};
// The fog's drift, the scene wind since scene format version 5 (ADR-0037 section 5): steady, as the
// version 4 to 5 migration gives the version 4 file.
constexpr aurore::world::WindSettings kFogSceneWind{.velocity = {1.0F, 0.0F, 0.5F},
                                                    .gustiness = 0.0F};
struct FogLamp {
    const char* name;
    Vec3 position;
    std::array<float, 3> color;
};
constexpr float kFogLampIntensity = 20000.0F; // cd
constexpr float kFogLampRange = 10.0F;        // m
constexpr FogLamp kFogLamps[] = {
    {"Lamp Warm", {-2.0F, 1.5F, 1.0F}, {1.0F, 0.6F, 0.3F}},
    {"Lamp Cool", {2.5F, 1.5F, -1.5F}, {0.4F, 0.6F, 1.0F}},
};

void build_fog_scene(Scene& scene, const ImportedFacts& facts) {
    build_sky_scene(scene, facts);
    scene.set_fog(kFogSceneFog);
    scene.set_wind(kFogSceneWind);
    scene.set_exposure({.ev100 = kFogSceneEv100});
    Registry& registry = scene.registry();
    registry.get<Transform>(named(registry, "Sun")).rotation =
        glm::quatLookAt(glm::normalize(kFogSunDirection), Vec3{0.0F, 1.0F, 0.0F});
    for (const FogLamp& lamp : kFogLamps) {
        const Entity entity = add_named(scene, lamp.name, Transform{.position = lamp.position});
        Light light = aurore::world::default_light(LightType::Point);
        light.color = lamp.color;
        light.intensity = kFogLampIntensity;
        light.range = kFogLampRange;
        registry.emplace<Light>(entity, light);
    }
}

std::filesystem::path fog_scene_path() {
    return std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes" /
           "fog_scene.json";
}

// The file's bytes with every CR removed: Scene::save writes text (CRLF on Windows) and the
// repository stores the scenes with LF (.gitattributes), so a checkout and a fresh save differ only
// there.
std::string file_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::erase(bytes, '\r');
    return bytes;
}

void no_prepare(Scene& /*scene*/) {}

// The committed starter scene in Play, with helpers to place the player and drive it tick by tick.
struct StarterPlay {
    std::unique_ptr<Scene> scene = std::make_unique<Scene>();
    SelectionState selection;
    PlaySession session;
    Entity player = kNullEntity;

    StarterPlay() {
        REQUIRE(scene->load(starter_path()));
        REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
        player = session.character_entity();
        REQUIRE(player != kNullEntity);
    }
    StarterPlay(const StarterPlay&) = delete;
    StarterPlay& operator=(const StarterPlay&) = delete;
    StarterPlay(StarterPlay&&) = delete;
    StarterPlay& operator=(StarterPlay&&) = delete;
    ~StarterPlay() {
        static_cast<void>(session.stop(scene, selection));
    }

    Vec3 feet() {
        return scene->registry().get<Transform>(player).position;
    }
    Vec3 position_of(const char* name) {
        const Entity entity = named(scene->registry(), name);
        REQUIRE(entity != kNullEntity);
        return scene->registry().get<Transform>(entity).position;
    }
    // Moving the runtime Transform teleports the character at the next tick (ADR-0028 T002).
    void place(Vec3 position) {
        scene->registry().get<Transform>(player).position = position;
        run(20, ActionState{}); // settle
    }
    void run(int ticks, const ActionState& actions) {
        for (int i = 0; i < ticks; ++i) {
            REQUIRE(session.advance(scene, selection, kTick, actions).stepped);
        }
    }
    // At the default yaw, move.y = 1 walks -Z and move.x = 1 walks +X.
    void walk(int ticks, float x, float y) {
        ActionState actions;
        actions.move = {.x = x, .y = y};
        run(ticks, actions);
    }
};

} // namespace

TEST_CASE("Write the starter scene", "[.][starter-generate]") {
    const ImportedFacts facts = read_imported_facts();
    Scene scene;
    build_starter(scene, facts);
    std::filesystem::create_directories(starter_path().parent_path());
    REQUIRE(scene.save(starter_path()));
    SUCCEED("wrote " + starter_path().string());
}

TEST_CASE("Write the sky scene", "[.][sky-scene-generate]") {
    const ImportedFacts facts = read_imported_facts();
    Scene scene;
    build_sky_scene(scene, facts);
    std::filesystem::create_directories(sky_scene_path().parent_path());
    REQUIRE(scene.save(sky_scene_path()));
    SUCCEED("wrote " + sky_scene_path().string());
}

TEST_CASE("Write the fog scene", "[.][fog-scene-generate]") {
    const ImportedFacts facts = read_imported_facts();
    Scene scene;
    build_fog_scene(scene, facts);
    std::filesystem::create_directories(fog_scene_path().parent_path());
    REQUIRE(scene.save(fog_scene_path()));
    SUCCEED("wrote " + fog_scene_path().string());
}

TEST_CASE("The committed sky scene is the starter layout under the computed sky",
          "[starter][sky]") {
    Scene sky;
    REQUIRE(sky.load(sky_scene_path()));
    Scene starter;
    REQUIRE(starter.load(starter_path()));

    CHECK_FALSE(sky.environment().has_value());
    CHECK(sky.sky() == kSkySceneSky);
    CHECK(sky.exposure().ev100 == kSkySceneEv100);
    const Entity sun = named(sky.registry(), "Sun");
    REQUIRE(sun != kNullEntity);
    CHECK(sky.registry().get<Light>(sun).intensity == kSkySunIlluminance);
    CHECK(sky.registry().get<Transform>(sun).rotation ==
          starter.registry().get<Transform>(named(starter.registry(), "Sun")).rotation);

    // The same entities with the same names and places; only the sun's light differs.
    std::size_t entities = 0;
    for (auto [entity, name] : aurore::ecs::View<Name>(starter.registry())) {
        const Entity twin = named(sky.registry(), name.value);
        REQUIRE(twin != kNullEntity);
        CHECK(sky.registry().get<Transform>(twin).position ==
              starter.registry().get<Transform>(entity).position);
        ++entities;
    }
    std::size_t sky_entities = 0;
    for (auto [entity, name] : aurore::ecs::View<Name>(sky.registry())) {
        static_cast<void>(entity);
        static_cast<void>(name);
        ++sky_entities;
    }
    CHECK(sky_entities == entities);
}

TEST_CASE("The sky scene is reproducible byte for byte (line endings aside)", "[starter][sky]") {
    const ImportedFacts facts = read_imported_facts();
    Scene scene;
    build_sky_scene(scene, facts);
    const auto path = std::filesystem::temp_directory_path() / "aurore-sky-scene-check.json";
    REQUIRE(scene.save(path));
    const std::string generated = file_bytes(path);
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    REQUIRE_FALSE(generated.empty());
    CHECK(generated == file_bytes(sky_scene_path()));
}

TEST_CASE("The committed fog scene is the sky scene in fog with a low sun and two lamps",
          "[starter][fog]") {
    Scene fog;
    REQUIRE(fog.load(fog_scene_path()));
    Scene sky;
    REQUIRE(sky.load(sky_scene_path()));

    CHECK(fog.fog() == kFogSceneFog);
    CHECK(fog.wind() == kFogSceneWind);
    CHECK(fog.sky() == sky.sky());
    CHECK_FALSE(fog.environment().has_value());
    CHECK(fog.exposure().ev100 == kFogSceneEv100);
    Registry& registry = fog.registry();
    const Entity sun = named(registry, "Sun");
    REQUIRE(sun != kNullEntity);
    const Light& sky_sun = sky.registry().get<Light>(named(sky.registry(), "Sun"));
    CHECK(registry.get<Light>(sun).intensity == sky_sun.intensity);
    CHECK(registry.get<Light>(sun).color == sky_sun.color);
    // The sun is low and its light travels north through the arch's opening (toward -Z).
    const Vec3 travel = registry.get<Transform>(sun).rotation * Vec3{0.0F, 0.0F, -1.0F};
    const float elevation = std::asin(-travel.y) / kDegrees;
    CHECK(elevation > 5.0F);
    CHECK(elevation < 20.0F);
    CHECK(travel.z < -0.9F);

    std::size_t lamps = 0;
    for (auto [entity, light] : aurore::ecs::View<Light>(registry)) {
        if (light.type == LightType::Point) {
            CHECK(light.intensity == kFogLampIntensity);
            CHECK(light.range == kFogLampRange);
            CHECK_FALSE(light.cast_shadows);
            ++lamps;
        }
        static_cast<void>(entity);
    }
    CHECK(lamps == std::size(kFogLamps));

    // Every sky-scene entity is there, in the same place; only the lamps are added.
    std::size_t sky_entities = 0;
    for (auto [entity, name] : aurore::ecs::View<Name>(sky.registry())) {
        const Entity twin = named(registry, name.value);
        REQUIRE(twin != kNullEntity);
        CHECK(registry.get<Transform>(twin).position ==
              sky.registry().get<Transform>(entity).position);
        ++sky_entities;
    }
    std::size_t fog_entities = 0;
    for (auto [entity, name] : aurore::ecs::View<Name>(registry)) {
        static_cast<void>(entity);
        static_cast<void>(name);
        ++fog_entities;
    }
    CHECK(fog_entities == sky_entities + std::size(kFogLamps));
}

TEST_CASE("The fog scene is reproducible byte for byte (line endings aside)", "[starter][fog]") {
    const ImportedFacts facts = read_imported_facts();
    Scene scene;
    build_fog_scene(scene, facts);
    const auto path = std::filesystem::temp_directory_path() / "aurore-fog-scene-check.json";
    REQUIRE(scene.save(path));
    const std::string generated = file_bytes(path);
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    REQUIRE_FALSE(generated.empty());
    CHECK(generated == file_bytes(fog_scene_path()));
}

TEST_CASE("The committed starter scene loads with its sky, bodies, character and camera",
          "[character][starter]") {
    Scene scene;
    REQUIRE(scene.load(starter_path()));
    Registry& registry = scene.registry();

    // The Kloppenheim sky, shown as the background.
    REQUIRE(scene.environment().has_value());
    CHECK(scene.environment()->asset == kSky);
    CHECK(scene.environment()->visible);

    const Entity player = named(registry, "Player");
    REQUIRE(player != kNullEntity);
    CHECK(registry.get<CharacterController>(player) == CharacterController{});
    CHECK(registry.get<Transform>(player).position == kPlayerStart);
    CHECK(aurore::world::classify_character(registry, player).has_value());
    std::size_t characters = 0;
    for (auto [entity, controller] : aurore::ecs::View<CharacterController>(registry)) {
        static_cast<void>(entity);
        static_cast<void>(controller);
        ++characters;
    }
    CHECK(characters == 1);

    // Every collider is on an eligible physics body (a root); only the three crates move.
    std::size_t bodies = 0;
    std::size_t dynamic = 0;
    for (auto [entity, collider] : aurore::ecs::View<Collider>(registry)) {
        static_cast<void>(collider);
        INFO(registry.get<Name>(entity).value);
        CHECK(aurore::world::classify_physics_body(registry, entity).has_value());
        if (registry.get<RigidBody>(entity).motion_type == MotionType::Dynamic) {
            CHECK(registry.get<Name>(entity).value.starts_with("Crate "));
            ++dynamic;
        }
        ++bodies;
    }
    // Floor, 4 walls, platform, 7 steps, ramp, 3 arch parts, 3 rock blocks, 3 crates, barrier,
    // barrel, bench, sphere, plaque.
    CHECK(bodies == 28);
    CHECK(dynamic == 3);

    // Everything drawn uses the built-in cube or an imported mesh, with a material except the
    // player's torso and head (the default material, ADR-0031 section 2), and every root that draws
    // is a body (the crate lids, the plaque's mesh and the player's body are children).
    const std::unordered_set<AssetId> meshes{aurore::editor::builtin_cube_id(),
                                             kCrateAsset.mesh,
                                             kBarrelAsset.mesh,
                                             kBarrierAsset.mesh,
                                             kBenchAsset.mesh,
                                             kSphereMesh,
                                             kPlaqueMesh};
    std::size_t drawn = 0;
    for (auto [entity, renderer] : aurore::ecs::View<MeshRenderer>(registry)) {
        INFO(registry.get<Name>(entity).value);
        CHECK(meshes.contains(renderer.mesh));
        const std::string& name = registry.get<Name>(entity).value;
        CHECK(registry.has<MaterialRef>(entity) == (name != "Torso" && name != "Head"));
        CHECK((registry.has<aurore::world::Parent>(entity) || registry.has<Collider>(entity)));
        ++drawn;
    }
    // The 28 bodies but the plaque root, the three lids, the plaque's mesh and the player's three
    // body boxes.
    CHECK(drawn == 34);

    CHECK(named(registry, "Sun") != kNullEntity);
    const Entity camera = named(registry, "Follow Camera");
    REQUIRE(camera != kNullEntity);
    CHECK(registry.get<aurore::world::Camera>(camera) == aurore::world::Camera{});
    const aurore::world::PlayCameraChoice choice = aurore::world::choose_play_camera(registry);
    CHECK(choice.chosen == camera);
    CHECK(choice.ignored.empty());
}

TEST_CASE("The starter scene's player has a blocky body inside its capsule, facing -Z",
          "[character][starter]") {
    Scene scene;
    REQUIRE(scene.load(starter_path()));
    Registry& registry = scene.registry();
    const Entity player = named(registry, "Player");
    REQUIRE(player != kNullEntity);
    const CharacterController& capsule = registry.get<CharacterController>(player);

    // Exactly the three body boxes are the player's children, drawn by the built-in cube, with
    // no collider or body (the camera's cast and the character never see them).
    REQUIRE(registry.has<aurore::world::Children>(player));
    const auto& children = registry.get<aurore::world::Children>(player).children;
    REQUIRE(children.size() == std::size(kBodyParts));
    float head_front_z = 0.0F;
    float visor_back_z = 0.0F;
    float visor_front_z = 0.0F;
    for (const BodyPart& part : kBodyParts) {
        INFO(part.name);
        const Entity box = named(registry, part.name);
        REQUIRE(box != kNullEntity);
        CHECK(std::ranges::find(children, box) != children.end());
        CHECK(registry.get<aurore::world::Parent>(box).parent == player);
        CHECK(registry.get<MeshRenderer>(box).mesh == aurore::editor::builtin_cube_id());
        CHECK_FALSE(registry.has<Collider>(box));
        CHECK_FALSE(registry.has<RigidBody>(box));
        CHECK(registry.has<MaterialRef>(box) == part.steel);
        if (part.steel) {
            CHECK(registry.get<MaterialRef>(box).material == kSteel);
        }

        // The unit cube (+-0.5) scaled and placed by the box's local Transform: every corner lies
        // in the capsule's bounding cylinder, from the feet (the player's origin) to its height.
        const Transform& local = registry.get<Transform>(box);
        CHECK(local.rotation == kIdentity);
        const Vec3 half = local.scale * 0.5F;
        CHECK(local.position.y - half.y >= -1e-6F);
        CHECK(local.position.y + half.y <= capsule.height);
        for (const float sx : {-1.0F, 1.0F}) {
            for (const float sz : {-1.0F, 1.0F}) {
                const float x = local.position.x + (sx * half.x);
                const float z = local.position.z + (sz * half.z);
                CHECK(std::sqrt((x * x) + (z * z)) <= capsule.radius);
            }
        }
        if (std::string(part.name) == "Head") {
            head_front_z = local.position.z - half.z;
        }
        if (part.steel) {
            visor_back_z = local.position.z + half.z;
            visor_front_z = local.position.z - half.z;
        }
    }
    // The visor sits on the head's front face and protrudes toward -Z: the body faces -Z.
    CHECK(visor_back_z >= head_front_z);
    CHECK(visor_front_z < head_front_z);
    CHECK(registry.get<Transform>(player).rotation == kIdentity);
}

TEST_CASE("The starter scene's player body survives a save and a load", "[character][starter]") {
    Scene scene;
    REQUIRE(scene.load(starter_path()));
    const std::filesystem::path copy =
        std::filesystem::temp_directory_path() / "aurore_starter_body_roundtrip.json";
    REQUIRE(scene.save(copy));
    Scene reloaded;
    REQUIRE(reloaded.load(copy));
    std::filesystem::remove(copy);
    Registry& before = scene.registry();
    Registry& after = reloaded.registry();
    const Entity player = named(after, "Player");
    REQUIRE(player != kNullEntity);
    for (const BodyPart& part : kBodyParts) {
        INFO(part.name);
        const Entity original = named(before, part.name);
        const Entity box = named(after, part.name);
        REQUIRE(original != kNullEntity);
        REQUIRE(box != kNullEntity);
        CHECK(after.get<aurore::world::Parent>(box).parent == player);
        const Transform& a = before.get<Transform>(original);
        const Transform& b = after.get<Transform>(box);
        CHECK(a.position == b.position);
        CHECK(a.rotation == b.rotation);
        CHECK(a.scale == b.scale);
        CHECK(after.get<MeshRenderer>(box).mesh == before.get<MeshRenderer>(original).mesh);
        CHECK(after.has<MaterialRef>(box) == before.has<MaterialRef>(original));
        if (after.has<MaterialRef>(box)) {
            CHECK(after.get<MaterialRef>(box).material ==
                  before.get<MaterialRef>(original).material);
        }
    }
}

TEST_CASE("The starter scene's meshes, materials and sky resolve from the project",
          "[assets][starter]") {
    Scene scene;
    REQUIRE(scene.load(starter_path()));
    Registry& registry = scene.registry();
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());

    std::unordered_set<AssetId> materials;
    for (auto [entity, material] : aurore::ecs::View<MaterialRef>(registry)) {
        static_cast<void>(entity);
        materials.insert(material.material);
    }
    CHECK(materials.size() == 8); // 3 Sandbox materials, 4 props, the plaque
    for (const AssetId& material : materials) {
        INFO(material.to_string());
        CHECK(manager.resolve_material(material).status == ResolveStatus::Loaded);
    }
    for (auto [entity, renderer] : aurore::ecs::View<MeshRenderer>(registry)) {
        if (renderer.mesh == aurore::editor::builtin_cube_id()) {
            continue; // the editor's built-in cube, not a project asset
        }
        INFO(registry.get<Name>(entity).value);
        const ResolveStatus status = manager.resolve(renderer.mesh).status;
        REQUIRE((status == ResolveStatus::Loaded || status == ResolveStatus::AlreadyLoaded));
        // The entity draws a sub-mesh that exists.
        const aurore::assets::MeshAsset* mesh = manager.find(renderer.mesh);
        REQUIRE(mesh != nullptr);
        bool found = false;
        for (const auto& sub_mesh : mesh->sub_meshes) {
            found = found || sub_mesh.first_index == renderer.first_index;
        }
        CHECK(found);
    }
    REQUIRE(scene.environment().has_value());
    CHECK(manager.resolve_environment(scene.environment()->asset).status == ResolveStatus::Loaded);
}

TEST_CASE("On the starter scene the character climbs the stair onto the platform",
          "[character][starter]") {
    StarterPlay play;
    play.run(30, ActionState{});
    CHECK(std::abs(play.feet().y) < 0.05F); // on the floor

    // At the stair's foot, then -Z up the 0.25 m risers to the 2 m platform.
    play.place({(kStairMinX + kStairMaxX) / 2.0F, 0.0F, 0.0F});
    play.walk(96, 0.0F, 1.0F); // about 8 m: past the top step, short of the platform's far edge
    CHECK(play.feet().z < kPlatformMaxZ - 0.5F);
    CHECK(play.feet().z > kPlatformMinZ);
    CHECK(std::abs(play.feet().y - kPlatformTop) < 0.05F);
}

TEST_CASE("On the starter scene the character walks up the ramp onto the platform",
          "[character][starter]") {
    StarterPlay play;
    const float ramp_mid_z = (kRampMinZ + kRampMaxZ) / 2.0F;
    play.place({kPlatformMaxX + 6.0F, 0.0F, ramp_mid_z});
    play.walk(110, -1.0F, 0.0F); // -X, up the 25 degree ramp, short of the platform's far edge
    CHECK(play.feet().x < kPlatformMaxX - 0.5F);
    CHECK(play.feet().x > kPlatformMinX);
    CHECK(std::abs(play.feet().y - kPlatformTop) < 0.05F);
}

TEST_CASE("On the starter scene the courtyard's corners hold the character in",
          "[character][starter]") {
    StarterPlay play;
    const float d = std::numbers::sqrt2_v<float> / 2.0F;
    const float inner = kHalfCourt - 0.25F; // the capsule's radius is 0.3 m
    struct Corner {
        Vec3 start;
        float x;
        float y;
    };
    // The south-west, south-east and north-east corners (the platform fills the north-west).
    for (const Corner& corner :
         {Corner{{-6.0F, 0.0F, 6.0F}, -d, -d}, Corner{{6.0F, 0.0F, 6.0F}, d, -d},
          Corner{{9.0F, 0.0F, -9.0F}, d, d}}) {
        play.place(corner.start);
        play.walk(180, corner.x, corner.y);
        INFO(corner.start.x << ", " << corner.start.z);
        CHECK(std::abs(play.feet().x) < inner);
        CHECK(std::abs(play.feet().z) < inner);
        CHECK(std::abs(play.feet().x) > inner - 0.3F); // pressed into both walls
        CHECK(std::abs(play.feet().z) > inner - 0.3F);
        CHECK(std::abs(play.feet().y) < 0.05F);
    }
}

TEST_CASE("On the starter scene the barrier stops the character and a crate is pushed",
          "[character][starter]") {
    StarterPlay play;
    // The barrier lies along Z (yawed 90 degrees) at x = -4: walking -X into it stops the player.
    play.place({kBarrierPosition.x + 3.0F, 0.0F, kBarrierPosition.z});
    play.walk(90, -1.0F, 0.0F);
    CHECK(play.feet().x > kBarrierPosition.x + 0.3F);
    CHECK(std::abs(play.feet().y) < 0.05F);

    // The first crate, pushed -Z from behind.
    const Vec3 before = play.position_of("Crate 1");
    play.place({kCrateStarts[0].x, 0.0F, kCrateStarts[0].z + 2.0F});
    play.walk(60, 0.0F, 1.0F);
    CHECK(play.position_of("Crate 1").z < before.z - 0.5F);
}
