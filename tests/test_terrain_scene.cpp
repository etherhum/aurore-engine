// 0037:T002b (ADR-0035 sections 2, 5 and 7): the committed terrain scene in the Sandbox project,
// `projects/Sandbox/Assets/Scenes/terrain_scene.json` and its two sidecar files. A generated
// 128 m terrain whose weights come from the slope and height rules, shaded with the ambientCG
// Ground048 (dirt), Grass004 (grass) and Rock051 (rock, triplanar) sets, under the M32 computed sky
// and sun and the M33 height fog, with the starter scene's player (its blocky body) and a follow
// camera standing at the terrain's centre.
//
// The hidden case "[.][terrain-scene-generate]" registers the layer textures (their sidecars are
// committed) and writes the scene; run it only to change the scene on purpose:
//   build\msvc-debug\tests\aurore_cpu_tests.exe "[terrain-scene-generate]"
// The other cases load the committed files, so they test what File > Load opens in the editor.

#include <aurore/core/asset_id.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/input/actions.hpp>
#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/fog_settings.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/terrain_data.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <glm/gtc/quaternion.hpp>
#include <iterator>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include "../editor/builtin_assets.hpp"
#include "../editor/play_session.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "counting_device.hpp"
#include "sandbox_entity.hpp"

using aurore::assets::ResolveStatus;
using aurore::assets::TextureRole;
using aurore::core::AssetId;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Name;
using aurore::ecs::Registry;
using aurore::editor::PlaySession;
using aurore::editor::PlayStartStatus;
using aurore::editor::SceneAssets;
using aurore::editor::SelectionState;
using aurore::input::ActionState;
using aurore::scene_io::Scene;
using aurore::test::CountingDevice;
using aurore::world::CharacterController;
using aurore::world::Light;
using aurore::world::LightType;
using aurore::world::MaterialRef;
using aurore::world::MeshRenderer;
using aurore::world::Terrain;
using aurore::world::Transform;

namespace {

constexpr float kTick = 1.0F / 60.0F;

// The layer textures (their committed .meta.json ids) and the files they come from, relative to
// the project's Assets/ folder. Rock051 has no displacement map in the project: its ambient
// occlusion stands in as the height that drives the height blend. The grass has no roughness map:
// Grass004's averages 0.26, which made distant grass glitter like wet plastic towards the sun (seen
// live), so the layer keeps the shader's matte grass fallback (scene_renderer::
// kTerrainFallbackColors, 0.85).
struct LayerTexture {
    AssetId id;
    const char* file;
};
const LayerTexture kDirtColor{AssetId::from_string("d43569f1-df0b-492c-80f3-424b47d71a1d"),
                              "Textures/Ground048/Ground048_1K-JPG_Color.jpg"};
const LayerTexture kDirtNormal{AssetId::from_string("85a3b27e-bdee-4089-a9c3-e5d91a3eb4c6"),
                               "Textures/Ground048/Ground048_1K-JPG_NormalGL.jpg"};
const LayerTexture kDirtRoughness{AssetId::from_string("aab72e3a-f3e3-43d6-bd80-4d90c9f463e3"),
                                  "Textures/Ground048/Ground048_1K-JPG_Roughness.jpg"};
const LayerTexture kDirtHeight{AssetId::from_string("916722af-17ad-4c25-9163-76123724762d"),
                               "Textures/Ground048/Ground048_1K-JPG_Displacement.jpg"};
const LayerTexture kGrassColor{AssetId::from_string("5d55c04c-bd04-4b00-bfd2-894910360f91"),
                               "Textures/Grass004/Grass004_1K-JPG_Color.jpg"};
const LayerTexture kGrassNormal{AssetId::from_string("aaea15d6-5615-46d3-b3e3-521245baba0f"),
                                "Textures/Grass004/Grass004_1K-JPG_NormalGL.jpg"};
const LayerTexture kNoMap{AssetId{}, ""};
const LayerTexture kGrassHeight{AssetId::from_string("228afcb6-13d8-4a59-b9df-03228d0cfa72"),
                                "Textures/Grass004/Grass004_1K-JPG_Displacement.jpg"};
const LayerTexture kRockColor{AssetId::from_string("2fe7f393-e86a-4f0c-b556-7ba8ca2aeb2e"),
                              "Textures/Rock051/Rock051_1K-JPG_Color.jpg"};
const LayerTexture kRockNormal{AssetId::from_string("b4dec445-457f-43c1-a287-d6d4088ee30f"),
                               "Textures/Rock051/Rock051_1K-JPG_NormalGL.jpg"};
const LayerTexture kRockRoughness{AssetId::from_string("c7946fa2-343b-4f6f-8171-112bb5973581"),
                                  "Textures/Rock051/Rock051_1K-JPG_Roughness.jpg"};
const LayerTexture kRockHeight{AssetId::from_string("295fca68-9b90-456e-a657-53c0dd895bc3"),
                               "Textures/Rock051/Rock051_1K-JPG_AmbientOcclusion.jpg"};
const std::array<const LayerTexture*, 11> kLayerTextures{
    &kDirtColor,   &kDirtNormal, &kDirtRoughness, &kDirtHeight,    &kGrassColor, &kGrassNormal,
    &kGrassHeight, &kRockColor,  &kRockNormal,    &kRockRoughness, &kRockHeight};

const AssetId kSteel = AssetId::from_string("3f87ed29-5970-4e9e-a866-3a89722eed49");

// The terrain: 257 samples 0.5 m apart (128 m, inside the editor camera's 100 m far plane from
// the centre, KI-0022), 30 m of relief from the default generator settings at a 96 m wavelength.
constexpr std::uint32_t kSampleCount = 257;
constexpr float kSpacing = 0.5F;
constexpr float kHeightScale = 30.0F;
constexpr aurore::world::TerrainGenerator kGenerator{
    .seed = 7, .octaves = 6, .wavelength_meters = 96.0F, .persistence = 0.5F, .lacunarity = 2.0F};

// Under the M32 sky like the sky scene, the sun lower (about 33 degrees up) in the north-west, so
// the relief reads (-Z is north, +X east).
constexpr Vec3 kSunDirection{0.45F, -0.55F, 0.7F}; // where the light travels
constexpr float kSunIlluminance = 100000.0F;       // lux
constexpr aurore::world::SkySettings kSky{.aerosol_density = 1.0F,
                                          .ground_albedo = {0.3F, 0.3F, 0.3F}};
constexpr float kEv100 = 15.0F;
// A thin height fog over the valleys (the M33 fog), its volume covering the near terrain.
constexpr aurore::world::FogSettings kFog{.density = 0.015F,
                                          .base_height = -6.0F,
                                          .height_falloff = 0.12F,
                                          .albedo = {1.0F, 1.0F, 1.0F},
                                          .anisotropy = 0.6F,
                                          .noise_strength = 0.3F,
                                          .noise_scale = 16.0F,
                                          .volumetric_distance = 96.0F};
// The fog's drift, the scene wind since scene format version 5 (ADR-0037 section 5), steady.
constexpr aurore::world::WindSettings kWind{.velocity = {1.0F, 0.0F, 0.5F}, .gustiness = 0.0F};

// The starter scene's player body (0034:T001, ADR-0031): three built-in cubes inside the capsule.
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

std::filesystem::path project_dir() {
    return {AURORE_DEFAULT_PROJECT_DIR};
}

std::filesystem::path terrain_scene_path() {
    return project_dir() / "Assets" / "Scenes" / "terrain_scene.json";
}

Entity add_named(Scene& scene, const char* name, const Transform& transform) {
    Registry& registry = scene.registry();
    const Entity entity =
        aurore::test::add_sandbox_entity(registry, aurore::test::SandboxFamily::Terrain);
    registry.emplace<Transform>(entity, transform);
    registry.emplace<Name>(entity, Name{.value = name});
    return entity;
}

Entity named(Registry& registry, const std::string& name) {
    for (auto [entity, value] : aurore::ecs::View<Name>(registry)) {
        if (value.value == name) {
            return entity;
        }
    }
    return kNullEntity;
}

aurore::world::TerrainLayer layer(const LayerTexture& color, const LayerTexture& normal,
                                  const LayerTexture& roughness, const LayerTexture& height,
                                  float tiling, float contrast, bool triplanar) {
    return aurore::world::TerrainLayer{.base_color = color.id,
                                       .normal = normal.id,
                                       .roughness = roughness.id,
                                       .height = height.id,
                                       .tiling_meters = tiling,
                                       .blend_contrast = contrast,
                                       .triplanar = triplanar};
}

// The generated terrain with its rule weights.
Terrain make_scene_terrain() {
    Terrain settings;
    settings.sample_count = kSampleCount;
    settings.spacing = kSpacing;
    settings.height_scale = kHeightScale;
    settings.generator = kGenerator;
    settings.layers[aurore::world::kTerrainDirtLayer] =
        layer(kDirtColor, kDirtNormal, kDirtRoughness, kDirtHeight, 2.5F, 0.6F, false);
    settings.layers[aurore::world::kTerrainGrassLayer] =
        layer(kGrassColor, kGrassNormal, kNoMap, kGrassHeight, 2.0F, 0.4F, false);
    settings.layers[aurore::world::kTerrainRockLayer] =
        layer(kRockColor, kRockNormal, kRockRoughness, kRockHeight, 6.0F, 0.8F, true);
    Terrain terrain = aurore::procedural::make_generated_terrain(settings);
    aurore::world::apply_terrain_rules(terrain);
    return terrain;
}

constexpr std::uint32_t kCentre = (kSampleCount - 1) / 2;

void build_terrain_scene(Scene& scene) {
    Registry& registry = scene.registry();
    const Terrain terrain = make_scene_terrain();
    // The terrain's centre sample sits at the origin's height, so the player starts at y = 0.
    const float centre_height = aurore::world::terrain_sample_height(terrain, kCentre, kCentre);
    const Entity ground =
        add_named(scene, "Terrain", Transform{.position = {0.0F, -centre_height, 0.0F}});
    registry.emplace<Terrain>(ground, terrain);

    const Entity sun =
        add_named(scene, "Sun",
                  Transform{.position = {0.0F, 20.0F, 0.0F},
                            .rotation = glm::quatLookAt(glm::normalize(kSunDirection),
                                                        Vec3{0.0F, 1.0F, 0.0F})});
    Light light = aurore::world::default_light(LightType::Directional);
    light.color = {1.0F, 1.0F, 1.0F};
    light.intensity = kSunIlluminance;
    registry.emplace<Light>(sun, light);

    const Entity player = add_named(scene, "Player", Transform{.position = {0.0F, 0.0F, 0.0F}});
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
    const Entity camera =
        add_named(scene, "Follow Camera", Transform{.position = {0.0F, 3.0F, 5.0F}});
    registry.emplace<aurore::world::Camera>(camera, aurore::world::Camera{});

    scene.set_environment(std::nullopt);
    scene.set_sky(kSky);
    scene.set_exposure({.ev100 = kEv100});
    scene.set_fog(kFog);
    scene.set_wind(kWind);
}

// The file's bytes; text files (the scene) with every CR removed, as the repository stores them
// with LF (.gitattributes) and Scene::save writes CRLF on Windows.
std::string file_bytes(const std::filesystem::path& path, bool text) {
    std::ifstream in(path, std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (text) {
        std::erase(bytes, '\r');
    }
    return bytes;
}

// The scene's sidecar data files beside `scene_path`, by name.
std::vector<std::filesystem::path> sidecars(const std::filesystem::path& scene_path) {
    std::vector<std::filesystem::path> found;
    const std::string prefix = aurore::core::to_utf8(scene_path.stem()) + ".terrain";
    for (const auto& entry : std::filesystem::directory_iterator(scene_path.parent_path())) {
        if (aurore::core::to_utf8(entry.path().filename()).starts_with(prefix)) {
            found.push_back(entry.path().filename());
        }
    }
    std::ranges::sort(found);
    return found;
}

// The terrain's surface height in world space under (x, z), bilinear between its samples.
float ground_height(Registry& registry, float x, float z) {
    const Entity entity = named(registry, "Terrain");
    const Terrain& terrain = registry.get<Terrain>(entity);
    const Vec3 origin =
        aurore::world::terrain_origin(terrain, registry.get<Transform>(entity).position);
    const float u = (x - origin.x) / terrain.spacing;
    const float v = (z - origin.z) / terrain.spacing;
    const auto last = static_cast<float>(terrain.sample_count - 1);
    REQUIRE(u >= 0.0F);
    REQUIRE(v >= 0.0F);
    REQUIRE(u < last);
    REQUIRE(v < last);
    const auto x0 = static_cast<std::uint32_t>(std::floor(u));
    const auto z0 = static_cast<std::uint32_t>(std::floor(v));
    const float fx = u - static_cast<float>(x0);
    const float fz = v - static_cast<float>(z0);
    const auto h = [&](std::uint32_t sx, std::uint32_t sz) {
        return aurore::world::terrain_sample_height(terrain, sx, sz);
    };
    const float top = h(x0, z0) + ((h(x0 + 1, z0) - h(x0, z0)) * fx);
    const float bottom = h(x0, z0 + 1) + ((h(x0 + 1, z0 + 1) - h(x0, z0 + 1)) * fx);
    return origin.y + top + ((bottom - top) * fz);
}

void no_prepare(Scene& /*scene*/) {}

// Stops the Play session however the test case ends, like test_starter_scene's StarterPlay.
class StopOnExit {
public:
    StopOnExit(PlaySession& session, std::unique_ptr<Scene>& scene, SelectionState& selection)
        : session_(session), scene_(scene), selection_(selection) {}
    StopOnExit(const StopOnExit&) = delete;
    StopOnExit& operator=(const StopOnExit&) = delete;
    StopOnExit(StopOnExit&&) = delete;
    StopOnExit& operator=(StopOnExit&&) = delete;
    ~StopOnExit() {
        static_cast<void>(session_.stop(scene_, selection_));
    }

private:
    PlaySession& session_;
    std::unique_ptr<Scene>& scene_;
    SelectionState& selection_;
};

} // namespace

TEST_CASE("Write the terrain scene", "[.][terrain-scene-generate]") {
    // Registering the textures writes their sidecars on the first run and reuses them after.
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());
    for (const LayerTexture* texture : kLayerTextures) {
        const AssetId id =
            manager.database.import_project_texture(project_dir() / "Assets" / texture->file);
        INFO(texture->file << " is " << id.to_string());
        CHECK(id == texture->id);
    }
    Scene scene;
    build_terrain_scene(scene);
    std::filesystem::create_directories(terrain_scene_path().parent_path());
    REQUIRE(scene.save(terrain_scene_path()));
    SUCCEED("wrote " + terrain_scene_path().string());
}

TEST_CASE("The terrain scene is reproducible byte for byte (line endings aside)",
          "[terrain][terrain-scene]") {
    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "aurore_terrain_scene_test";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const std::filesystem::path generated = directory / terrain_scene_path().filename();
    Scene scene;
    build_terrain_scene(scene);
    REQUIRE(scene.save(generated));

    CHECK(file_bytes(generated, true) == file_bytes(terrain_scene_path(), true));
    const std::vector<std::filesystem::path> files = sidecars(generated);
    CHECK(files == sidecars(terrain_scene_path()));
    REQUIRE(files.size() == 2);
    for (const std::filesystem::path& file : files) {
        INFO(file.string());
        CHECK(file_bytes(directory / file, false) ==
              file_bytes(terrain_scene_path().parent_path() / file, false));
    }
    std::error_code ignored;
    std::filesystem::remove_all(directory, ignored);
}

TEST_CASE("The committed terrain scene holds a valid terrain under the sky and the fog",
          "[terrain][terrain-scene]") {
    Scene scene;
    REQUIRE(scene.load(terrain_scene_path()));
    Registry& registry = scene.registry();
    const Entity entity = named(registry, "Terrain");
    REQUIRE(entity != kNullEntity);
    CHECK(aurore::world::colliding_terrain(registry) == entity);
    const Terrain& terrain = registry.get<Terrain>(entity);
    REQUIRE(aurore::world::validate_terrain(terrain).has_value());
    CHECK(terrain.sample_count == kSampleCount);
    CHECK(terrain.layers[aurore::world::kTerrainRockLayer].triplanar);
    CHECK(scene.sky() == kSky);
    CHECK(scene.fog() == kFog);
    CHECK(scene.wind() == kWind);
    CHECK_FALSE(scene.environment().has_value());
    CHECK(named(registry, "Sun") != kNullEntity);
    CHECK(registry.has<CharacterController>(named(registry, "Player")));

    // The rules give each of dirt, grass and rock a visible share of the samples.
    std::array<std::size_t, 3> dominant{};
    const std::size_t samples = static_cast<std::size_t>(kSampleCount) * kSampleCount;
    for (std::size_t i = 0; i < samples; ++i) {
        const auto* w = &terrain.weights[i * 4];
        const auto best = std::max_element(w, w + 3) - w;
        ++dominant[static_cast<std::size_t>(best)];
    }
    INFO("dirt " << dominant[0] << ", grass " << dominant[1] << ", rock " << dominant[2]);
    for (const std::size_t count : dominant) {
        CHECK(count > samples / 50);
    }
}

TEST_CASE("The terrain scene's layer textures resolve from the project",
          "[terrain][terrain-scene]") {
    CountingDevice device;
    aurore::assets::AssetDatabase manager_db;
    aurore::residency::ResidencyManager manager_gpu{device, manager_db,
                                                    aurore::core::jobs::engine_pool()};
    SceneAssets manager{manager_db, manager_gpu};
    manager.database.open_project(aurore::assets::load_project(AURORE_DEFAULT_PROJECT_DIR).value());
    Scene scene;
    REQUIRE(scene.load(terrain_scene_path()));
    const Terrain& terrain = scene.registry().get<Terrain>(named(scene.registry(), "Terrain"));
    for (std::uint32_t i = 0; i < 3; ++i) {
        const aurore::world::TerrainLayer& layer = terrain.layers[i];
        INFO("layer " << i);
        CHECK(manager.resolve_texture(layer.base_color, TextureRole::Color).status ==
              ResolveStatus::Loaded);
        for (const AssetId& id : {layer.normal, layer.roughness, layer.height}) {
            if (!id.is_null()) {
                CHECK(manager.resolve_texture(id, TextureRole::Data).status ==
                      ResolveStatus::Loaded);
            }
        }
    }
    CHECK(terrain.layers[aurore::world::kTerrainGrassLayer].roughness.is_null());
}

TEST_CASE("In Play the character stands and walks on the terrain scene's ground",
          "[terrain][terrain-scene][character]") {
    auto scene = std::make_unique<Scene>();
    REQUIRE(scene->load(terrain_scene_path()));
    SelectionState selection;
    PlaySession session;
    REQUIRE(session.play(scene, selection, no_prepare).status == PlayStartStatus::Started);
    const StopOnExit stop(session, scene, selection);
    const Entity player = session.character_entity();
    REQUIRE(player != kNullEntity);
    Registry& registry = scene->registry();
    const auto run = [&](int ticks, const ActionState& actions) {
        for (int i = 0; i < ticks; ++i) {
            REQUIRE(session.advance(scene, selection, kTick, actions).stepped);
        }
    };

    run(60, ActionState{}); // settle
    Vec3 feet = registry.get<Transform>(player).position;
    CHECK(std::abs(feet.y - ground_height(registry, feet.x, feet.z)) < 0.15F);

    ActionState walk;
    walk.move = {.x = 0.0F, .y = 1.0F};
    run(120, walk);
    const Vec3 after = registry.get<Transform>(player).position;
    CHECK(glm::length(Vec3{after.x - feet.x, 0.0F, after.z - feet.z}) > 2.0F);
    CHECK(std::abs(after.y - ground_height(registry, after.x, after.z)) < 0.3F);
}
