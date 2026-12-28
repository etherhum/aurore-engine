// 0053:T009 (ADR-0056): the committed particle scene in the Sandbox project,
// `projects/Sandbox/Assets/Scenes/particle_scene.json`: the vegetation scene with a small forest
// around the player, a shelter in it, no grass, so that the leaves on the ground show, and a
// weather that goes from calm to a storm and to snow in Play.
//
// The hidden case "[.][particle-scene-generate]" writes it; run it only to change the scene on
// purpose:
//   scripts/dev.sh build && build/macos-debug/tests/aurore_cpu_tests "[particle-scene-generate]"

#include <aurore/core/asset_id.hpp>
#include <aurore/core/math.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/procedural/vegetation_scatter.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/weather.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <system_error>
#include <vector>

#include "../editor/builtin_assets.hpp"
#include "sandbox_character.hpp"
#include "sandbox_entity.hpp"

using aurore::core::AssetId;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::ecs::Name;
using aurore::ecs::Registry;
using aurore::scene_io::Scene;
using aurore::world::PlantInstance;
using aurore::world::PlantType;
using aurore::world::Terrain;
using aurore::world::Transform;
using aurore::world::Vegetation;
using aurore::world::Weather;

namespace {

namespace fs = std::filesystem;

// The Sandbox materials (their .meta.json ids).
const AssetId kWood = AssetId::from_string("ac47e271-1b7f-4ae1-8965-7b06bab79107");
const AssetId kSteel = AssetId::from_string("3f87ed29-5970-4e9e-a866-3a89722eed49");

constexpr float kForestHalfSide = 14.0F; // m; every leafy tree near the camera costs GPU time
constexpr Vec3 kForest{0.0F, 0.0F, -7.0F};
constexpr Vec3 kShelter{3.5F, 0.0F, -6.0F};
constexpr float kShelterHalfSide = 2.2F;
constexpr float kPostHalfSide = 0.08F;
constexpr float kHeadroom = 2.4F; // over the highest ground below the roof

fs::path scene_path(const char* name) {
    return fs::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes" / name;
}

// Calm, then a storm, then snow: indices of the ready states.
Weather scene_weather() {
    Weather weather = aurore::world::ready_weather();
    weather.sequence = {{.state = 1, .hold = 15.0F, .transition = 10.0F},
                        {.state = 4, .hold = 25.0F, .transition = 10.0F},
                        {.state = 5, .hold = 25.0F, .transition = 10.0F}};
    for (auto& state : weather.states) { // autumn
        state.conditions.particles.leaf_color_first = {0.40F, 0.09F, 0.02F};
        state.conditions.particles.leaf_color_second = {0.50F, 0.33F, 0.04F};
    }
    for (const std::uint32_t dark : {4U, 5U}) { // light enough to see by at a fixed exposure
        weather.states[dark].conditions.clouds.low_thickness = 600.0F;
        weather.states[dark].conditions.clouds.density = 0.012F;
    }
    return weather;
}

Entity named(Registry& registry, const char* name) {
    for (auto [entity, value] : aurore::ecs::View<Name>(registry)) {
        if (value.value == name) {
            return entity;
        }
    }
    return aurore::ecs::kNullEntity;
}

void add_box(Registry& registry, const char* name, Vec3 center, Vec3 half_extents,
             AssetId material) {
    const Entity entity =
        aurore::test::add_sandbox_entity(registry, aurore::test::SandboxFamily::Terrain);
    registry.emplace<Transform>(entity,
                                Transform{.position = center, .scale = half_extents * 2.0F});
    registry.emplace<Name>(entity, Name{.value = name});
    registry.emplace<aurore::world::MeshRenderer>(
        entity, aurore::world::MeshRenderer{.mesh = aurore::editor::builtin_cube_id()});
    registry.emplace<aurore::world::MaterialRef>(entity,
                                                 aurore::world::MaterialRef{.material = material});
    registry.emplace<aurore::world::RigidBody>(
        entity, aurore::world::RigidBody{.motion_type = aurore::physics::MotionType::Static});
    registry.emplace<aurore::world::Collider>(
        entity,
        aurore::world::Collider{.shape = aurore::physics::BoxShape{.half_extents = half_extents}});
}

void build_particle_scene(Scene& scene) {
    REQUIRE(scene.load(scene_path("vegetation_scene.json")));
    scene.set_weather(scene_weather());
    scene.set_exposure({.ev100 = 14.3F});
    Registry& registry = scene.registry();
    const Entity ground = named(registry, "Terrain");
    REQUIRE(registry.valid(ground));
    const Terrain terrain = registry.get<Terrain>(ground);
    const Vec3 translation = registry.get<Transform>(ground).position;

    // The forest: the scene's trees and firs, closer together, where some already stand.
    Vegetation& vegetation = registry.get<Vegetation>(named(registry, "Vegetation"));
    vegetation.grass.enabled = false; // its blades hide the leaves on the ground
    std::vector<std::uint32_t> trees;
    for (std::uint32_t i = 0; i < vegetation.plant_types.size(); ++i) {
        PlantType& type = vegetation.plant_types[i];
        if (type.tree) {
            const bool fir = type.name.starts_with("Fir");
            const float density = fir ? 0.8F : 2.6F; // on 100 square metres
            type.scatter.layer_density = {density, density, density, 0.0F};
            type.scatter.min_spacing = fir ? 3.0F : 4.0F;
            type.scatter.slope_max_degrees = 35.0F;
            trees.push_back(i);
        }
    }
    REQUIRE(aurore::procedural::scatter_vegetation(vegetation, terrain, translation,
                                                   {.min_x = kForest.x - kForestHalfSide,
                                                    .min_z = kForest.z - kForestHalfSide,
                                                    .max_x = kForest.x + kForestHalfSide,
                                                    .max_z = kForest.z + kForestHalfSide},
                                                   trees)
                .has_value());
    for (const std::uint32_t tree :
         trees) { // a clearing for the player, the camera and the shelter
        aurore::procedural::erase_plants(vegetation, 0.0F, 1.0F, 3.5F, tree);
        aurore::procedural::erase_plants(vegetation, kShelter.x, kShelter.z, 4.0F, tree);
    }
    aurore::procedural::erase_plants(vegetation, kShelter.x, kShelter.z, 2.8F, std::nullopt);

    const std::array<float, 2> sides{-kShelterHalfSide, kShelterHalfSide};
    float lowest = std::numeric_limits<float>::max();
    float highest = std::numeric_limits<float>::lowest();
    for (const float x : sides) {
        for (const float z : sides) {
            const auto height = aurore::world::terrain_height_at(
                terrain, kShelter.x + x - translation.x, kShelter.z + z - translation.z);
            REQUIRE(height.has_value());
            lowest = std::min(lowest, *height + translation.y);
            highest = std::max(highest, *height + translation.y);
        }
    }
    const float bottom = lowest - 0.3F;
    const float top = highest + kHeadroom;
    for (const float x : sides) {
        for (const float z : sides) {
            add_box(registry, "Shelter Post",
                    {kShelter.x + (0.9F * x), 0.5F * (bottom + top), kShelter.z + (0.9F * z)},
                    {kPostHalfSide, 0.5F * (top - bottom), kPostHalfSide}, kWood);
        }
    }
    add_box(registry, "Shelter Roof", {kShelter.x, top + 0.06F, kShelter.z},
            {kShelterHalfSide + 0.2F, 0.06F, kShelterHalfSide + 0.2F}, kSteel);

    // 0054:T008: the mannequin in place of the boxes, which go last so that each GUID is new.
    aurore::test::add_mannequin(scene, named(registry, "Player"),
                                aurore::test::SandboxFamily::Terrain);
    for (const char* box : {"Torso", "Head", "Visor"}) {
        registry.destroy(named(registry, box));
    }
}

// The bytes of a file, of a text without its CRs (Scene::save writes CRLF on Windows).
std::string file_bytes(const fs::path& path, bool text) {
    std::ifstream in(path, std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (text) {
        std::erase(bytes, '\r');
    }
    return bytes;
}

std::vector<fs::path> sidecars(const fs::path& scene) {
    std::vector<fs::path> found;
    const std::string prefix = aurore::core::to_utf8(scene.stem()) + ".";
    for (const auto& entry : fs::directory_iterator(scene.parent_path())) {
        if (aurore::core::to_utf8(entry.path().filename()).starts_with(prefix) &&
            entry.path().extension() != ".json") {
            found.push_back(entry.path().filename());
        }
    }
    std::ranges::sort(found);
    return found;
}

} // namespace

TEST_CASE("Write the particle scene", "[.][particle-scene-generate]") {
    Scene scene;
    build_particle_scene(scene);
    REQUIRE(scene.save(scene_path("particle_scene.json")));
}

TEST_CASE("The particle scene is reproducible byte for byte (line endings aside)",
          "[weather][particle-scene]") {
    const fs::path directory = fs::temp_directory_path() / "aurore_particle_scene_test";
    fs::remove_all(directory);
    fs::create_directories(directory);
    const fs::path committed = scene_path("particle_scene.json");
    const fs::path generated = directory / committed.filename();
    Scene scene;
    build_particle_scene(scene);
    REQUIRE(scene.save(generated));

    CHECK(file_bytes(generated, true) == file_bytes(committed, true));
    const std::vector<fs::path> files = sidecars(generated);
    CHECK(files == sidecars(committed));
    REQUIRE(files.size() == 3); // the terrain's heights and weights, the plants
    for (const fs::path& file : files) {
        INFO(file.string());
        CHECK(file_bytes(directory / file, false) ==
              file_bytes(committed.parent_path() / file, false));
    }
    std::error_code ignored;
    fs::remove_all(directory, ignored);
}

TEST_CASE("The committed particle scene has a forest, a shelter and every kind of particle",
          "[weather][particle-scene]") {
    Scene scene;
    REQUIRE(scene.load(scene_path("particle_scene.json")));
    REQUIRE(scene.weather().has_value());
    CHECK(*scene.weather() == scene_weather());
    float dust = 0.0F;
    float pollen = 0.0F;
    float leaves = 0.0F;
    float rain = 0.0F;
    float snow = 0.0F;
    for (const auto& step : scene.weather()->sequence) {
        const auto& particles = scene.weather()->states[step.state].conditions.particles;
        dust = std::max(dust, particles.dust);
        pollen = std::max(pollen, particles.pollen);
        leaves = std::max(leaves, particles.leaves);
        rain = std::max(rain, particles.rain);
        snow = std::max(snow, particles.snow);
    }
    CHECK(std::min({dust, pollen, leaves, rain, snow}) > 0.0F);

    Registry& registry = scene.registry();
    CHECK(registry.valid(named(registry, "Shelter Roof")));
    const Entity player = named(registry, "Player");
    CHECK(registry.get<aurore::world::CharacterController>(player) ==
          aurore::test::mannequin_controller());
    CHECK(registry.get<aurore::world::Animator>(player) == aurore::test::mannequin_clips());
    CHECK_FALSE(registry.valid(named(registry, "Torso")));
    const Vegetation& vegetation = registry.get<Vegetation>(named(registry, "Vegetation"));
    const auto near = std::ranges::count_if(vegetation.instances, [&](const PlantInstance& plant) {
        return vegetation.plant_types[plant.plant_type].tree &&
               std::abs(plant.position[0] - kForest.x) < kForestHalfSide &&
               std::abs(plant.position[2] - kForest.z) < kForestHalfSide;
    });
    INFO(near << " trees");
    CHECK(near >= 15);
    CHECK(near <= 60);
}
