// 0038:T002 (ADR-0037 sections 4, 5 and 7): the vegetation data, its binary `.veg` sidecar, the
// scene wind that replaces the fog's wind, and scene format version 5 with its version 4 to 5
// migration. Window-free: no rendering, no editor UI.

#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/component_serialization.hpp>
#include <aurore/scene_io/fog_settings.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_io/scene_migration.hpp>
#include <aurore/scene_io/sidecars.hpp>
#include <aurore/scene_io/wind_settings.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

#include "../editor/environment_state.hpp"
#include "project_test_support.hpp"

using aurore::core::AssetId;
using aurore::scene_io::Scene;
using aurore::test::TempDir;
using aurore::world::Collider;
using aurore::world::GrassSettings;
using aurore::world::PlantInstance;
using aurore::world::PlantPart;
using aurore::world::PlantType;
using aurore::world::Transform;
using aurore::world::Vegetation;
using aurore::world::WindSettings;
namespace scene_io = aurore::scene_io;
namespace world = aurore::world;
namespace ecs = aurore::ecs;

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

// A vegetation with two plant types (a fern of two parts and a tree with a trunk), non-default
// grass and three instances, every value away from its default so a lost key shows.
Vegetation sample_vegetation() {
    Vegetation vegetation;
    PlantType fern;
    fern.name = "fern_02";
    fern.mesh = AssetId::from_string("bccf2b88-8a2d-4ac3-a426-39bbf26d7a7d");
    fern.parts = {
        PlantPart{.first_index = 0,
                  .material = AssetId::from_string("e7485fca-0099-4bdf-ad4f-e439beff7d91"),
                  .position = {0.1F, 0.0F, -0.2F},
                  .rotation = {0.92387953F, 0.0F, 0.38268343F, 0.0F},
                  .scale = {1.0F, 1.5F, 1.0F}},
        PlantPart{.first_index = 1,
                  .material = AssetId{},
                  .position = {1.0F, 0.0F, 1.0F},
                  .rotation = {1.0F, 0.0F, 0.0F, 0.0F},
                  .scale = {1.0F, 1.0F, 1.0F}},
    };
    fern.draw_distance = 45.5F;
    fern.cast_shadows = false;
    fern.stiffness = 0.125F;
    fern.scatter = {.layer_density = {0.0F, 12.5F, 0.5F, 0.0F},
                    .slope_min_degrees = 2.0F,
                    .slope_max_degrees = 25.0F,
                    .height_min = 0.1F,
                    .height_max = 0.7F,
                    .scale_min = 0.6F,
                    .scale_max = 1.4F,
                    .min_spacing = 0.75F,
                    .seed = 4242};
    PlantType tree;
    tree.name = "tree_small_02";
    tree.tree = true;
    tree.stiffness = 0.9F;
    tree.draw_distance = 300.0F;
    tree.trunk = Collider{.center = {0.0F, 1.5F, 0.0F},
                          .shape = aurore::physics::SphereShape{.radius = 0.3F}};
    vegetation.plant_types = {fern, tree};
    vegetation.grass = GrassSettings{.enabled = false,
                                     .layer_density = {1.0F, 30.0F, 0.0F, 2.5F},
                                     .height_min = 0.2F,
                                     .height_max = 0.9F,
                                     .width_min = 0.01F,
                                     .width_max = 0.04F,
                                     .color_variation = 0.35F,
                                     .draw_distance = 75.0F};
    vegetation.instances = {
        PlantInstance{
            .plant_type = 0, .position = {1.25F, 3.5F, -7.0F}, .yaw = 0.5F, .scale = 1.1F},
        PlantInstance{
            .plant_type = 1, .position = {-20.0F, 8.0F, 4.0F}, .yaw = -2.0F, .scale = 0.8F},
        PlantInstance{
            .plant_type = 0, .position = {0.1F, -0.3F, 1.0e-3F}, .yaw = 3.0F, .scale = 2.0F},
    };
    return vegetation;
}

std::vector<std::uint8_t> file_bytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void write_bytes(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
}

nlohmann::json read_json(const std::filesystem::path& path) {
    std::ifstream file(path);
    return nlohmann::json::parse(file);
}

void write_json(const std::filesystem::path& path, const nlohmann::json& root) {
    std::ofstream file(path);
    file << root.dump(2);
}

nlohmann::json transform_json() {
    return {{"position", {0.0, 0.0, 0.0}},
            {"rotation", {1.0, 0.0, 0.0, 0.0}},
            {"scale", {1.0, 1.0, 1.0}}};
}

// A scene of one entity holding `vegetation`.
Scene scene_with(const Vegetation& vegetation) {
    Scene scene;
    const ecs::Entity entity = scene.registry().create();
    scene.registry().emplace<Transform>(entity, Transform{});
    scene.registry().emplace<Vegetation>(entity, vegetation);
    return scene;
}

// The number of entities with a Transform (every entity these scenes save).
std::size_t entity_count(Scene& scene) {
    std::size_t count = 0;
    for (auto [entity, transform] : ecs::View<Transform>(scene.registry())) {
        (void)entity;
        (void)transform;
        ++count;
    }
    return count;
}

// The one vegetation of a loaded scene, or nullptr.
const Vegetation* vegetation_of(Scene& scene) {
    const world::VegetationChoice choice = world::choose_vegetation(scene.registry());
    return choice.found ? &scene.registry().get<Vegetation>(choice.entity) : nullptr;
}

} // namespace

TEST_CASE("valid vegetation passes and every out-of-range value is refused with its cause",
          "[vegetation]") {
    CHECK(world::validate_vegetation(Vegetation{}).has_value());
    CHECK(world::validate_vegetation(sample_vegetation()).has_value());

    const std::vector<std::pair<const char*, std::function<void(Vegetation&)>>> breaks = {
        {"type", [](Vegetation& v) { v.instances[0].plant_type = 2; }},
        {"position", [](Vegetation& v) { v.instances[1].position[1] = kNaN; }},
        {"yaw", [](Vegetation& v) { v.instances[2].yaw = kNaN; }},
        {"scale", [](Vegetation& v) { v.instances[0].scale = 0.0F; }},
        {"draw distance", [](Vegetation& v) { v.plant_types[0].draw_distance = 0.0F; }},
        {"draw distance",
         [](Vegetation& v) { v.plant_types[1].draw_distance = world::kMaxPlantDrawDistance * 2; }},
        {"stiffness", [](Vegetation& v) { v.plant_types[0].stiffness = 1.5F; }},
        {"trunk",
         [](Vegetation& v) {
             v.plant_types[1].trunk.shape = aurore::physics::SphereShape{.radius = -1.0F};
         }},
        {"slope", [](Vegetation& v) { v.plant_types[0].scatter.slope_max_degrees = 1.0F; }},
        {"height", [](Vegetation& v) { v.plant_types[0].scatter.height_max = 1.5F; }},
        {"scale range", [](Vegetation& v) { v.plant_types[0].scatter.scale_min = 0.0F; }},
        {"density", [](Vegetation& v) { v.plant_types[0].scatter.layer_density[2] = -1.0F; }},
        {"spacing", [](Vegetation& v) { v.plant_types[0].scatter.min_spacing = kNaN; }},
        {"part", [](Vegetation& v) { v.plant_types[0].parts[1].scale.y = 0.0F; }},
        {"grass density", [](Vegetation& v) { v.grass.layer_density[1] = 1.0e6F; }},
        {"blade height", [](Vegetation& v) { v.grass.height_max = 0.1F; }},
        {"blade width", [](Vegetation& v) { v.grass.width_min = 0.0F; }},
        {"colour", [](Vegetation& v) { v.grass.color_variation = 2.0F; }},
        {"grass distance", [](Vegetation& v) { v.grass.draw_distance = 0.0F; }},
    };
    for (const auto& [what, poison] : breaks) {
        INFO(what);
        Vegetation broken = sample_vegetation();
        poison(broken);
        const auto result = world::validate_vegetation(broken);
        REQUIRE_FALSE(result.has_value());
        CHECK_FALSE(result.error().empty());
    }
    // The settings check ignores the instances.
    Vegetation dangling = sample_vegetation();
    dangling.instances[0].plant_type = 99;
    CHECK(world::validate_vegetation_settings(dangling).has_value());

    Vegetation crowded;
    crowded.plant_types.resize(world::kMaxPlantTypes + 1);
    CHECK_FALSE(world::validate_vegetation(crowded).has_value());
}

TEST_CASE("the .veg sidecar is a little-endian header then 24 B records", "[vegetation]") {
    const std::vector<PlantInstance> instances = {PlantInstance{
        .plant_type = 0x01020304U, .position = {1.0F, -2.0F, 0.5F}, .yaw = 0.0F, .scale = 1.0F}};
    const std::vector<std::uint8_t> bytes = scene_io::encode_vegetation_instances(instances);
    REQUIRE(bytes.size() == scene_io::kVegetationHeaderSize + scene_io::kVegetationRecordSize);
    const std::vector<std::uint8_t> header(bytes.begin(), bytes.begin() + 16);
    CHECK(header ==
          std::vector<std::uint8_t>{'A', 'V', 'E', 'G', 1, 0, 0, 0, 24, 0, 0, 0, 1, 0, 0, 0});
    // The type, then x = 1.0f (0x3F800000) and y = -2.0f (0xC0000000), little endian.
    CHECK(std::vector<std::uint8_t>(bytes.begin() + 16, bytes.begin() + 28) ==
          std::vector<std::uint8_t>{4, 3, 2, 1, 0, 0, 0x80, 0x3F, 0, 0, 0, 0xC0});

    const auto decoded = scene_io::decode_vegetation_instances(bytes);
    REQUIRE(decoded.has_value());
    CHECK(*decoded == instances);

    const auto empty =
        scene_io::decode_vegetation_instances(scene_io::encode_vegetation_instances({}));
    REQUIRE(empty.has_value());
    CHECK(empty->empty());
}

TEST_CASE("malformed .veg bytes are refused with a diagnostic", "[vegetation]") {
    const std::vector<std::uint8_t> good =
        scene_io::encode_vegetation_instances(sample_vegetation().instances);
    const std::vector<std::pair<const char*, std::function<void(std::vector<std::uint8_t>&)>>>
        breaks = {
            {"short header", [](std::vector<std::uint8_t>& b) { b.resize(10); }},
            {"magic", [](std::vector<std::uint8_t>& b) { b[0] = 'X'; }},
            {"version", [](std::vector<std::uint8_t>& b) { b[4] = 2; }},
            {"record size", [](std::vector<std::uint8_t>& b) { b[8] = 20; }},
            {"truncated", [](std::vector<std::uint8_t>& b) { b.pop_back(); }},
            {"trailing", [](std::vector<std::uint8_t>& b) { b.push_back(0); }},
            {"count", [](std::vector<std::uint8_t>& b) { b[12] = 4; }},
            {"too many", [](std::vector<std::uint8_t>& b) { b[15] = 0x7F; }},
        };
    for (const auto& [what, poison] : breaks) {
        INFO(what);
        std::vector<std::uint8_t> broken = good;
        poison(broken);
        const auto result = scene_io::decode_vegetation_instances(broken);
        REQUIRE_FALSE(result.has_value());
        CHECK_FALSE(result.error().message.empty());
    }
}

TEST_CASE("the in-memory vegetation entry round-trips and refuses unusable values",
          "[vegetation]") {
    const Vegetation original = sample_vegetation();
    nlohmann::json j;
    world::to_json(j, original);
    REQUIRE(j.at("instances").is_binary());
    const auto parsed = world::vegetation_from_json(j);
    REQUIRE(parsed.has_value());
    CHECK(*parsed == original);

    // Missing settings take their defaults; only the instances are required.
    nlohmann::json minimal = {{"instances", j.at("instances")}};
    minimal["instances"] = nlohmann::json::binary(
        nlohmann::json::binary_t::container_type(scene_io::encode_vegetation_instances({})));
    const auto defaults = world::vegetation_from_json(minimal);
    REQUIRE(defaults.has_value());
    CHECK(*defaults == Vegetation{});

    const std::vector<std::pair<const char*, std::function<void(nlohmann::json&)>>> breaks = {
        {"not an object", [](nlohmann::json& v) { v = nlohmann::json::array(); }},
        {"no instances", [](nlohmann::json& v) { v.erase("instances"); }},
        {"text instances", [](nlohmann::json& v) { v["instances"] = "AVEG"; }},
        {"types", [](nlohmann::json& v) { v["plant_types"] = 3; }},
        {"mesh", [](nlohmann::json& v) { v["plant_types"][0]["mesh"] = "not-a-uuid"; }},
        {"part", [](nlohmann::json& v) { v["plant_types"][0]["parts"][0]["rotation"] = {1, 0}; }},
        {"trunk", [](nlohmann::json& v) { v["plant_types"][1]["trunk"] = {{"shape", "cone"}}; }},
        {"bool", [](nlohmann::json& v) { v["plant_types"][0]["tree"] = 1; }},
        {"seed", [](nlohmann::json& v) { v["plant_types"][0]["scatter"]["seed"] = -1; }},
        {"grass", [](nlohmann::json& v) { v["grass"]["height_min"] = "tall"; }},
        // The instances name a third plant type the entry does not have.
        {"dangling", [](nlohmann::json& v) { v["plant_types"].erase(1); }},
    };
    for (const auto& [what, poison] : breaks) {
        INFO(what);
        nlohmann::json broken = j;
        poison(broken);
        const auto result = world::vegetation_from_json(broken);
        REQUIRE_FALSE(result.has_value());
        CHECK_FALSE(result.error().empty());
    }
}

TEST_CASE("a scene with vegetation and wind saves, loads and saves byte-identically",
          "[vegetation][scene]") {
    TempDir dir("aurore_vegetation_");
    Scene original = scene_with(sample_vegetation());
    original.set_wind(WindSettings{.velocity = {2.5F, 0.0F, -1.25F}, .gustiness = 0.6F});
    const auto first = dir.root / "meadow.json";
    REQUIRE(original.save(first));

    // The scene names its sidecar; the instances are not in the JSON.
    const nlohmann::json written = read_json(first);
    CHECK(written.at("version") == scene_io::kSceneFileVersion);
    CHECK(written.at("wind") == scene_io::wind_settings_to_json(original.wind()));
    const nlohmann::json& entry = written.at("entities").at(0).at("components").at("Vegetation");
    // Content-addressed (ADR-0042 Decision 5): "<stem>.vegetation.<hash16>.veg".
    const std::string veg_name = scene_io::content_addressed_name(
        "meadow", "vegetation",
        scene_io::encode_vegetation_instances(sample_vegetation().instances), ".veg");
    CHECK(entry.at("instances_file") == veg_name);
    CHECK_FALSE(entry.contains("instances"));
    const auto veg_path = dir.root / veg_name;
    REQUIRE(std::filesystem::exists(veg_path));
    CHECK(file_bytes(veg_path) ==
          scene_io::encode_vegetation_instances(sample_vegetation().instances));

    Scene loaded;
    REQUIRE(loaded.load(first));
    const Vegetation* vegetation = vegetation_of(loaded);
    REQUIRE(vegetation != nullptr);
    CHECK(*vegetation == sample_vegetation()); // every float bit for bit
    CHECK(loaded.wind() == original.wind());

    const auto second = dir.root / "copy" / "meadow.json";
    std::filesystem::create_directories(second.parent_path());
    REQUIRE(loaded.save(second));
    CHECK(file_bytes(second) == file_bytes(first));
    CHECK(file_bytes(second.parent_path() / veg_name) == file_bytes(veg_path));

    // The component registry carries the vegetation like the terrain (Play's copy, undo).
    nlohmann::json in_memory;
    world::to_json(in_memory, *vegetation);
    CHECK(world::vegetation_from_json(in_memory) == *vegetation);
}

TEST_CASE("a missing or malformed .veg file, or a second vegetation, is dropped with the rest "
          "loading",
          "[vegetation][scene]") {
    TempDir dir("aurore_vegetation_");
    const auto path = dir.root / "meadow.json";
    REQUIRE(scene_with(sample_vegetation()).save(path));
    const std::string veg_name =
        read_json(path)["entities"][0]["components"]["Vegetation"]["instances_file"];
    const auto veg_path = dir.root / veg_name;
    const std::vector<std::uint8_t> good = file_bytes(veg_path);

    const auto loads_without_vegetation = [&] {
        Scene loaded;
        REQUIRE(loaded.load(path));
        CHECK(vegetation_of(loaded) == nullptr);
        CHECK(entity_count(loaded) == 1); // the entity itself loads
    };

    std::filesystem::remove(veg_path);
    loads_without_vegetation();

    std::vector<std::uint8_t> truncated = good;
    truncated.resize(truncated.size() - 3);
    write_bytes(veg_path, truncated);
    loads_without_vegetation();

    // A record naming a plant type the scene does not have.
    std::vector<std::uint8_t> dangling = good;
    dangling[scene_io::kVegetationHeaderSize] = 9;
    write_bytes(veg_path, dangling);
    loads_without_vegetation();

    // A sidecar name that would leave the scene's directory is refused.
    write_bytes(veg_path, good);
    nlohmann::json root = read_json(path);
    root["entities"][0]["components"]["Vegetation"]["instances_file"] = "../" + veg_name;
    write_json(path, root);
    loads_without_vegetation();

    // Two entities with a vegetation: the first loads, the second is refused.
    root["entities"][0]["components"]["Vegetation"]["instances_file"] = veg_name;
    nlohmann::json second = root["entities"][0];
    second["id"] = 1;
    second["guid"] =
        second.at("guid") == "0000000000000001" ? "0000000000000002" : "0000000000000001";
    root["entities"].push_back(second);
    write_json(path, root);
    Scene loaded;
    REQUIRE(loaded.load(path));
    const world::VegetationChoice choice = world::choose_vegetation(loaded.registry());
    CHECK(choice.found);
    CHECK(choice.ignored == 0);
    CHECK(entity_count(loaded) == 2);
}

TEST_CASE("the wind entry parses, defaults and refuses malformed values", "[vegetation][wind]") {
    const auto defaults = scene_io::wind_settings_from_json(nlohmann::json::object());
    REQUIRE(defaults.settings.has_value());
    CHECK(*defaults.settings == WindSettings{});

    const WindSettings authored{.velocity = {-3.0F, 0.5F, 250.0F}, .gustiness = 1.0F};
    const auto parsed =
        scene_io::wind_settings_from_json(scene_io::wind_settings_to_json(authored));
    REQUIRE(parsed.settings.has_value());
    CHECK(*parsed.settings == authored);

    for (const nlohmann::json& bad :
         {nlohmann::json(3), nlohmann::json{{"velocity", {1.0, 2.0}}},
          nlohmann::json{{"velocity", {1.0, "x", 2.0}}}, nlohmann::json{{"gustiness", 1.5}},
          nlohmann::json{{"gustiness", -0.1}}, nlohmann::json{{"gustiness", "high"}}}) {
        INFO(bad.dump());
        const auto result = scene_io::wind_settings_from_json(bad);
        CHECK_FALSE(result.settings.has_value());
        CHECK_FALSE(result.error.empty());
    }

    // A scene file without or with a malformed wind loads the default.
    TempDir dir("aurore_wind_");
    const auto path = dir.root / "windless.json";
    Scene scene;
    scene.set_wind(authored);
    REQUIRE(scene.save(path));
    nlohmann::json root = read_json(path);
    root.erase("wind");
    write_json(path, root);
    REQUIRE(scene.load(path));
    CHECK(scene.wind() == WindSettings{});
    scene.set_wind(authored);
    root["wind"] = {{"gustiness", 7}};
    write_json(path, root);
    REQUIRE(scene.load(path));
    CHECK(scene.wind() == WindSettings{});
}

TEST_CASE("the version 4 to 5 migration moves the fog's wind into the scene wind",
          "[vegetation][migration]") {
    const nlohmann::json fog = {{"density", 0.02}, {"wind", {1.5, -0.25, 3.0}}};
    const nlohmann::json v4 = {
        {"version", 4},
        {"entities",
         {{{"id", 0},
           {"parent_ref", nullptr},
           {"components", {{"Transform", transform_json()}, {"Vegetation", {{"x", 1}}}}}}}},
        {"fog", fog},
        {"wind", {{"velocity", {9.0, 9.0, 9.0}}}}};
    const nlohmann::json v5 = scene_io::migrate_scene_v4_to_v5(v4);
    CHECK(v5.at("version") == 5);
    CHECK(v5.at("wind") == nlohmann::json{{"velocity", {1.5, -0.25, 3.0}}, {"gustiness", 0.0}});
    CHECK(v5.at("fog") == nlohmann::json{{"density", 0.02}});
    // The stray component a version 4 reader ignored is dropped; the rest is untouched.
    CHECK(v5.at("entities").at(0).at("components") ==
          nlohmann::json{{"Transform", transform_json()}});

    // No fog, or a fog without a wind: the version 4 fog default (WindSettings' velocity).
    nlohmann::json plain = v4;
    plain.erase("fog");
    const nlohmann::json expected_default = {{"velocity", {1.0, 0.0, 0.0}}, {"gustiness", 0.0}};
    CHECK(scene_io::migrate_scene_v4_to_v5(plain).at("wind") == expected_default);
    plain["fog"] = {{"density", 0.02}};
    CHECK(scene_io::migrate_scene_v4_to_v5(plain).at("wind") == expected_default);
    CHECK(scene_io::migrate_scene_v4_to_v5(plain).at("fog") == plain.at("fog"));

    // A fog whose wind version 4 refused (so it had no fog) still has no fog.
    for (const nlohmann::json& bad_wind :
         {nlohmann::json{1.0, 2.0}, nlohmann::json{1.0, "x", 2.0}, nlohmann::json("east")}) {
        nlohmann::json refused = v4;
        refused["fog"]["wind"] = bad_wind;
        const nlohmann::json migrated = scene_io::migrate_scene_v4_to_v5(refused);
        CHECK_FALSE(migrated.contains("fog"));
        CHECK(migrated.at("wind") == expected_default);
    }

    CHECK_THROWS_AS(scene_io::migrate_scene_v4_to_v5(nlohmann::json{{"version", 3}}),
                    std::invalid_argument);
    CHECK(scene_io::kSceneFileVersion == 6);
}

TEST_CASE("a version 4 fog scene loads with the same fog and the same drift",
          "[vegetation][migration]") {
    TempDir dir("aurore_wind_");
    const auto path = dir.root / "fog_v4.json";
    const nlohmann::json v4 = {
        {"version", 4},
        {"entities",
         {{{"id", 0}, {"parent_ref", nullptr}, {"components", {{"Transform", transform_json()}}}}}},
        {"exposure", {{"ev100", 12.0}}},
        {"fog",
         {{"density", 0.04},
          {"base_height", 0.0},
          {"height_falloff", 0.15},
          {"albedo", {1.0, 1.0, 1.0}},
          {"anisotropy", 0.6},
          {"noise_strength", 0.4},
          {"noise_scale", 8.0},
          {"wind", {1.0, 0.0, 0.5}},
          {"volumetric_distance", 128.0}}}};
    write_json(path, v4);

    Scene loaded;
    REQUIRE(loaded.load(path));
    REQUIRE(loaded.fog().has_value());
    CHECK(loaded.fog()->density == 0.04F);
    CHECK(loaded.fog()->noise_scale == 8.0F);
    CHECK(loaded.wind() == WindSettings{.velocity = {1.0F, 0.0F, 0.5F}, .gustiness = 0.0F});

    // The renderer's fog drifts exactly as version 4's did.
    const auto fog = aurore::editor::fog_settings_for(loaded);
    REQUIRE(fog.has_value());
    CHECK(fog->wind.x == 1.0F);
    CHECK(fog->wind.y == 0.0F);
    CHECK(fog->wind.z == 0.5F);
    CHECK(fog->density == 0.04F);

    // The re-saved fog has no wind of its own.
    REQUIRE(loaded.save(path));
    const nlohmann::json saved = read_json(path);
    CHECK(saved.at("version") == scene_io::kSceneFileVersion);
    CHECK_FALSE(saved.at("fog").contains("wind"));
    CHECK(saved.at("wind").at("velocity") == nlohmann::json{1.0, 0.0, 0.5});
}
