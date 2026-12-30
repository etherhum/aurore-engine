// 0055:T005 (ADR-0059): the committed day scene in the Sandbox project,
// `projects/Sandbox/Assets/Scenes/day_scene.json`: the vegetation scene with a grove around the
// player, a few clouds and mist, a day that passes in two minutes of Play and an exposure that
// adapts to the image.
//
// The hidden case "[.][day-scene-generate]" writes it; run it only to change the scene on purpose:
//   scripts/dev.sh build && build/macos-debug/tests/aurore_cpu_tests "[day-scene-generate]"

#include <aurore/core/math.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/procedural/vegetation_scatter.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/time_of_day.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/weather.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "sandbox_character.hpp"
#include "sandbox_entity.hpp"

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

namespace {

namespace fs = std::filesystem;

constexpr float kGroveHalfSide = 12.0F; // m; every leafy tree near the camera costs GPU time
constexpr Vec3 kGrove{0.0F, 0.0F, -8.0F};

// The sun and the full moon set ahead of the player, a little to the left.
constexpr aurore::world::TimeOfDay kTime{
    .hour = 9.0F, .day_minutes = 2.0F, .noon_elevation_degrees = 50.0F, .north_degrees = -70.0F};

// The darkest place is above the light of the moon, so that a night looks like one.
constexpr aurore::world::ExposureSettings kExposure{.adaptive = true, .min_ev100 = -2.0F};

fs::path scene_path(const char* name) {
    return fs::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes" / name;
}

Entity named(Registry& registry, const char* name) {
    for (auto [entity, value] : aurore::ecs::View<Name>(registry)) {
        if (value.value == name) {
            return entity;
        }
    }
    return aurore::ecs::kNullEntity;
}

void build_day_scene(Scene& scene) {
    REQUIRE(scene.load(scene_path("vegetation_scene.json")));
    scene.set_time_of_day(kTime);
    scene.set_exposure(kExposure);
    // The ready state "Few clouds", without a weather that changes it.
    scene.set_clouds(aurore::world::ready_weather().states.at(1).conditions.clouds);

    Registry& registry = scene.registry();
    const Entity ground = named(registry, "Terrain");
    REQUIRE(registry.valid(ground));
    const Terrain terrain = registry.get<Terrain>(ground);
    const Vec3 translation = registry.get<Transform>(ground).position;
    Vegetation& vegetation = registry.get<Vegetation>(named(registry, "Vegetation"));
    std::vector<std::uint32_t> trees;
    for (std::uint32_t i = 0; i < vegetation.plant_types.size(); ++i) {
        PlantType& type = vegetation.plant_types[i];
        if (type.tree) {
            const bool fir = type.name.starts_with("Fir");
            const float density = fir ? 0.5F : 0.9F; // on 100 square metres
            type.scatter.layer_density = {density, density, density, 0.0F};
            type.scatter.min_spacing = fir ? 3.0F : 4.0F;
            type.scatter.slope_max_degrees = 35.0F;
            trees.push_back(i);
        }
    }
    REQUIRE(aurore::procedural::scatter_vegetation(vegetation, terrain, translation,
                                                   {.min_x = kGrove.x - kGroveHalfSide,
                                                    .min_z = kGrove.z - kGroveHalfSide,
                                                    .max_x = kGrove.x + kGroveHalfSide,
                                                    .max_z = kGrove.z + kGroveHalfSide},
                                                   trees)
                .has_value());
    for (const std::uint32_t tree : trees) { // a clearing for the player and the camera
        aurore::procedural::erase_plants(vegetation, 0.0F, 1.0F, 3.5F, tree);
    }

    // The mannequin in place of the boxes, which go last so that each GUID is new.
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

TEST_CASE("Write the day scene", "[.][day-scene-generate]") {
    Scene scene;
    build_day_scene(scene);
    REQUIRE(scene.save(scene_path("day_scene.json")));
}

TEST_CASE("The day scene is reproducible byte for byte (line endings aside)", "[time][day-scene]") {
    const fs::path directory = fs::temp_directory_path() / "aurore_day_scene_test";
    fs::remove_all(directory);
    fs::create_directories(directory);
    const fs::path committed = scene_path("day_scene.json");
    const fs::path generated = directory / committed.filename();
    Scene scene;
    build_day_scene(scene);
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

TEST_CASE("The committed day scene shows a day in two minutes among trees", "[time][day-scene]") {
    Scene scene;
    REQUIRE(scene.load(scene_path("day_scene.json")));
    REQUIRE(scene.time_of_day().has_value());
    CHECK(scene.time_of_day()->passes);
    CHECK(scene.time_of_day()->day_minutes == 2.0F);
    CHECK(scene.exposure().adaptive);
    CHECK(scene.sky().has_value());
    CHECK(scene.clouds().has_value());
    CHECK_FALSE(scene.weather().has_value());

    Registry& registry = scene.registry();
    const Entity player = named(registry, "Player");
    CHECK(registry.get<aurore::world::Animator>(player) == aurore::test::mannequin_clips());
    const Vegetation& vegetation = registry.get<Vegetation>(named(registry, "Vegetation"));
    const auto near = std::ranges::count_if(vegetation.instances, [&](const PlantInstance& plant) {
        return vegetation.plant_types[plant.plant_type].tree &&
               std::abs(plant.position[0] - kGrove.x) < kGroveHalfSide &&
               std::abs(plant.position[2] - kGrove.z) < kGroveHalfSide;
    });
    INFO(near << " trees");
    CHECK(near >= 8);
    CHECK(near <= 40);
}
