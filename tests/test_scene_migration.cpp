// 0035:T001b (ADR-0033 sections 5 and 6): scene format version 2, the pure version 1 to 2
// migration (relative intensities times K = 1.2 * 2^15 and an EV100 of 15, so the exposure cancels
// K), the optional `exposure` and `sky` root entries and the repository scenes at version 2.
// 0036:T001a (ADR-0034 section 7): version 3, the version 2 to 3 migration chained after it and
// the optional `fog` root entry; the repository scenes are now saved at version 3.
// 0037:T001 (ADR-0035 section 5): version 4 with the identity version 3 to 4 step (its own cases
// are in test_terrain.cpp); the repository scenes were then saved at version 4.
// 0038:T002 (ADR-0037 sections 5 and 7): version 5 moves the fog's wind into the root `wind`
// (test_vegetation_data.cpp). 0042:T001 (ADR-0040 Decision 4) adds entity GUIDs in version 6.
#include <aurore/core/light_units.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/fog_settings.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_io/scene_migration.hpp>
#include <aurore/scene_io/sky_settings.hpp>
#include <aurore/world/components.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

#include "test_scratch.hpp"

using aurore::scene_io::Scene;
using aurore::world::ExposureSettings;
using aurore::world::FogSettings;
using aurore::world::Light;
using aurore::world::LightType;
using aurore::world::SkySettings;
using aurore::world::Transform;
using Catch::Approx;
namespace core = aurore::core;
namespace scene_io = aurore::scene_io;
namespace world = aurore::world;

namespace {

constexpr double kK = static_cast<double>(core::kRelativeIntensityScale);

std::filesystem::path temp_scene_path(const std::string& name) {
    return std::filesystem::temp_directory_path() / ("aurore_migration_" + name + ".json");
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
    return {{"position", {0.0, 1.0, 0.0}},
            {"rotation", {1.0, 0.0, 0.0, 0.0}},
            {"scale", {1.0, 1.0, 1.0}}};
}

// A version 1 document with a sun, a point light, a light without an intensity, a light whose
// intensity is not a number, a mesh entity and an environment.
nlohmann::json version_1_document() {
    nlohmann::json entities = nlohmann::json::array();
    entities.push_back({{"id", 0},
                        {"parent_ref", nullptr},
                        {"components",
                         {{"Transform", transform_json()},
                          {"Name", "Sun"},
                          {"Light",
                           {{"type", "directional"},
                            {"color", {1.0, 0.97, 0.92}},
                            {"intensity", 0.6},
                            {"range", 0.0},
                            {"cast_shadows", true}}}}}});
    entities.push_back(
        {{"id", 1},
         {"parent_ref", 0},
         {"components",
          {{"Transform", transform_json()},
           {"Light",
            {{"type", "point"}, {"intensity", 6.0}, {"range", 2.2}, {"cast_shadows", false}}}}}});
    entities.push_back(
        {{"id", 2},
         {"parent_ref", nullptr},
         {"components", {{"Transform", transform_json()}, {"Light", {{"type", "point"}}}}}});
    entities.push_back({{"id", 3},
                        {"parent_ref", nullptr},
                        {"components",
                         {{"Transform", transform_json()},
                          {"Light", {{"type", "directional"}, {"intensity", "bright"}}}}}});
    entities.push_back({{"id", 4},
                        {"parent_ref", nullptr},
                        {"components", {{"Transform", transform_json()}, {"Name", "Box"}}}});
    return {{"version", 1},
            {"entities", entities},
            {"environment",
             {{"asset", "0c6c6308-3ec2-407c-bb45-135d0b9d0c03"},
              {"intensity", 1.5},
              {"yaw_degrees", 30.0},
              {"visible", true}}}};
}

std::vector<Light> lights_of(Scene& loaded) {
    std::vector<Light> lights;
    for (auto [entity, light] : aurore::ecs::View<Light>(loaded.registry())) {
        (void)entity;
        lights.push_back(light);
    }
    return lights;
}

} // namespace

TEST_CASE("the version 1 to 2 migration scales the intensities and adds the default exposure",
          "[scene][migration]") {
    const nlohmann::json v1 = version_1_document();
    const nlohmann::json v2 = scene_io::migrate_scene_v1_to_v2(v1);

    // The expected version 2 document: the same document with exactly these changes.
    nlohmann::json expected = v1;
    expected["version"] = 2;
    expected["exposure"] = {{"ev100", 15.0}};
    expected["entities"][0]["components"]["Light"]["intensity"] = 0.6 * kK;
    expected["entities"][1]["components"]["Light"]["intensity"] = 6.0 * kK;
    expected["environment"]["intensity"] = 1.5 * kK;
    CHECK(v2 == expected);

    // An absent intensity stays absent and a non-number is left for the loader.
    CHECK_FALSE(v2.at("entities").at(2).at("components").at("Light").contains("intensity"));
    CHECK(v2.at("entities").at(3).at("components").at("Light").at("intensity") == "bright");
    // A stray version 1 `sky` key (ignored by version 1 readers) never turns the sky on.
    nlohmann::json with_sky = v1;
    with_sky["sky"] = {{"aerosol_density", 2.0}};
    CHECK(scene_io::migrate_scene_v1_to_v2(with_sky) == expected);
    // The input is not modified (a pure function of its argument).
    CHECK(v1 == version_1_document());
}

TEST_CASE("the migration refuses a document that is not version 1, and the chain reads 1 to 11",
          "[scene][migration]") {
    nlohmann::json v2 = scene_io::migrate_scene_v1_to_v2(version_1_document());
    CHECK_THROWS_AS(scene_io::migrate_scene_v1_to_v2(v2), std::invalid_argument);
    const nlohmann::json v3 = scene_io::migrate_scene_v2_to_v3(v2);
    const nlohmann::json v4 = scene_io::migrate_scene_v3_to_v4(v3);
    const nlohmann::json v5 = scene_io::migrate_scene_v4_to_v5(v4);
    const nlohmann::json v6 = scene_io::migrate_scene_v5_to_v6(v5);
    CHECK_THROWS_AS(scene_io::migrate_scene_v5_to_v6(v4), std::invalid_argument);
    CHECK_THROWS_AS(scene_io::migrate_scene_v5_to_v6(v6), std::invalid_argument);
    const nlohmann::json v7 = scene_io::migrate_scene_v6_to_v7(v6);
    const nlohmann::json v8 = scene_io::migrate_scene_v7_to_v8(v7);
    const nlohmann::json v9 = scene_io::migrate_scene_v8_to_v9(v8);
    const nlohmann::json v10 = scene_io::migrate_scene_v9_to_v10(v9);
    const nlohmann::json v11 = scene_io::migrate_scene_v10_to_v11(v10);
    CHECK(scene_io::migrate_scene_document(v11) == v11);
    CHECK(scene_io::migrate_scene_document(v10) == v11);
    CHECK(scene_io::migrate_scene_document(v9) == v11);
    CHECK(scene_io::migrate_scene_document(v8) == v11);
    CHECK(scene_io::migrate_scene_document(v7) == v11);
    CHECK(scene_io::migrate_scene_document(v6) == v11);
    CHECK(scene_io::migrate_scene_document(v5) == v11);
    CHECK(scene_io::migrate_scene_document(v4) == v11);
    CHECK(scene_io::migrate_scene_document(v3) == v11);
    CHECK(scene_io::migrate_scene_document(v2) == v11);
    CHECK(scene_io::migrate_scene_document(version_1_document()) == v11);
    CHECK(scene_io::kSceneFileVersion == 11);

    for (const nlohmann::json& bad :
         {nlohmann::json{{"version", 0}, {"entities", nlohmann::json::array()}},
          nlohmann::json{{"version", 12}, {"entities", nlohmann::json::array()}},
          nlohmann::json{{"version", "1"}, {"entities", nlohmann::json::array()}},
          nlohmann::json{{"version", 1.5}, {"entities", nlohmann::json::array()}},
          nlohmann::json{{"entities", nlohmann::json::array()}}, nlohmann::json::array()}) {
        CAPTURE(bad.dump());
        CHECK_THROWS_AS(scene_io::migrate_scene_document(bad), std::invalid_argument);
    }
}

TEST_CASE("a version 8 character runs as fast as it walked and reaches its speed at once",
          "[scene][migration][character]") {
    nlohmann::json v8 = {{"version", 8}, {"entities", nlohmann::json::array()}};
    const auto add = [&](const nlohmann::json& character) {
        const std::size_t id = v8["entities"].size();
        v8["entities"].push_back(
            {{"id", id},
             {"guid", std::format("{:016x}", id + 1)},
             {"parent_ref", nullptr},
             {"components",
              {{"Transform", transform_json()}, {"CharacterController", character}}}});
    };
    add({{"radius", 0.4}, {"walk_speed", 3.25}});
    add({{"radius", 0.4}}); // walked at the default speed of version 8
    // Keys that a version 8 reader ignored.
    add({{"walk_speed", 2.0}, {"run_speed", 9.0}, {"acceleration", "slow"}});
    add("not a character");
    v8["entities"][0]["components"]["Animator"] = {{"idle", "Idle_Loop"}};

    nlohmann::json expected = v8;
    expected["version"] = 9;
    expected["entities"][0]["components"].erase("Animator");
    const std::array<double, 3> speeds{3.25, 5.0, 2.0};
    for (std::size_t i = 0; i < speeds.size(); ++i) {
        auto& character = expected["entities"][i]["components"]["CharacterController"];
        character["run_speed"] = speeds.at(i);
        character["acceleration"] = 0.0;
    }
    CHECK(scene_io::migrate_scene_v8_to_v9(v8) == expected);
    CHECK_THROWS_AS(scene_io::migrate_scene_v8_to_v9(expected), std::invalid_argument);

    const auto& directory = aurore::test::process_scratch_root();
    std::filesystem::create_directories(directory);
    const auto path = directory / "version_8.json";
    write_json(path, v8);
    Scene loaded;
    REQUIRE(loaded.load(path));
    std::vector<world::CharacterController> characters;
    for (auto [entity, character] :
         aurore::ecs::View<world::CharacterController>(loaded.registry())) {
        (void)entity;
        characters.push_back(character);
    }
    REQUIRE(characters.size() == 3); // the unusable one is dropped, as before
    CHECK(characters[0] ==
          world::CharacterController{.radius = 0.4F, .walk_speed = 3.25F, .run_speed = 3.25F});
    CHECK(characters[1] == world::CharacterController{.radius = 0.4F});
    CHECK(characters[2] == world::CharacterController{.walk_speed = 2.0F, .run_speed = 2.0F});
}

TEST_CASE("the lights of version 9 keep their values and take the defaults of the new ones",
          "[scene][migration][light]") {
    nlohmann::json v9 = {{"version", 9}, {"entities", nlohmann::json::array()}};
    const auto add = [&](const nlohmann::json& light) {
        const std::size_t id = v9["entities"].size();
        v9["entities"].push_back(
            {{"id", id},
             {"guid", std::format("{:016x}", id + 1)},
             {"parent_ref", nullptr},
             {"components", {{"Transform", transform_json()}, {"Light", light}}}});
    };
    const nlohmann::json lamp = {{"type", "point"}, {"intensity", 12.5}, {"range", 4.0}};
    // Keys that a version 9 reader ignored, also where a version 10 reader would refuse them.
    nlohmann::json stray = lamp;
    stray.update({{"inner_angle_degrees", 90}, {"outer_angle_degrees", 1}, {"fog_strength", 7}});
    add(lamp);
    add(stray);
    add({{"type", "spot"}}); // refused by a version 9 reader: the entity had no light
    add("not a light");

    nlohmann::json expected = v9;
    expected["version"] = 10;
    expected["entities"][1]["components"]["Light"] = lamp;
    expected["entities"][2]["components"].erase("Light");
    CHECK(scene_io::migrate_scene_v9_to_v10(v9) == expected);
    CHECK_THROWS_AS(scene_io::migrate_scene_v9_to_v10(expected), std::invalid_argument);
}

TEST_CASE("versions 1 through 5 acquire stable distinct GUIDs in memory and save as version 11",
          "[scene][migration][guid]") {
    const auto& directory = aurore::test::process_scratch_root();
    std::filesystem::create_directories(directory);
    const auto path = directory / "legacy.json";
    const auto copy = directory / "upgraded.json";
    for (int version = 1; version <= 5; ++version) {
        CAPTURE(version);
        const nlohmann::json legacy = {{"version", version},
                                       {"entities",
                                        {{{"id", 0},
                                          {"parent_ref", nullptr},
                                          {"components", {{"Transform", transform_json()}}}},
                                         {{"id", 1},
                                          {"parent_ref", 0},
                                          {"guid", "ignored by old readers"},
                                          {"components", {{"Transform", transform_json()}}}}}}};
        const auto migrated = scene_io::migrate_scene_document(legacy);
        CHECK(migrated == scene_io::migrate_scene_document(legacy));
        REQUIRE(migrated.at("version") == scene_io::kSceneFileVersion);
        const auto& entities = migrated.at("entities");
        REQUIRE(entities.size() == 2);
        CHECK(entities.at(0).at("guid") != entities.at(1).at("guid"));

        write_json(path, legacy);
        Scene loaded;
        REQUIRE(loaded.load(path));
        CHECK(read_json(path) == legacy);
        REQUIRE(loaded.save(copy));
        const auto saved = read_json(copy);
        CHECK(saved.at("version") == scene_io::kSceneFileVersion);
        REQUIRE(saved.at("entities").size() == 2);
        for (const auto& entity : entities) {
            const auto id = entity.at("id").get<std::size_t>();
            const auto guid = entity.at("guid").get<std::string>();
            CHECK(guid.size() == 16);
            CHECK(guid.find_first_not_of("0123456789abcdef") == std::string::npos);
            CHECK(guid != "0000000000000000");
            CHECK(saved.at("entities").at(id).at("guid") == guid);
            CHECK(saved.at("entities").at(id).at("parent_ref") == entity.at("parent_ref"));
        }
    }
}

TEST_CASE("the exposure times the migrated intensities equals the version 1 values",
          "[scene][migration][exposure]") {
    // What the shaders see: intensity times the exposure (ADR-0033 section 5). At the migrated
    // EV100 of 15 the product is the version 1 intensity, to float rounding.
    const float exposure = core::exposure_from_ev100(core::kDefaultEv100);
    CHECK(exposure * core::kRelativeIntensityScale == Approx(1.0F).epsilon(1e-6));
    for (const float old_value : {0.0F, 0.05F, 0.6F, 1.0F, 3.0F, 6.0F, 250.0F}) {
        CAPTURE(old_value);
        const float migrated = static_cast<float>(static_cast<double>(old_value) * kK);
        CHECK(migrated * exposure == Approx(old_value).epsilon(1e-6));
    }
    // The fresh-light defaults are version 1's times K, so a new light looks as it did.
    CHECK(aurore::world::default_light(LightType::Directional).intensity ==
          Approx(0.6F * core::kRelativeIntensityScale));
    CHECK(aurore::world::default_light(LightType::Point).intensity ==
          Approx(6.0F * core::kRelativeIntensityScale));
    CHECK(world::EnvironmentSettings{}.intensity == core::kRelativeIntensityScale);
    // exposure_from_ev100: one stop halves it; a non-finite EV100 is the default.
    CHECK(core::exposure_from_ev100(16.0F) == Approx(exposure * 0.5F));
    CHECK(core::exposure_from_ev100(std::numeric_limits<float>::quiet_NaN()) == exposure);
    // A finite EV100 is clamped to the authorable range, so the multiplier is finite and non-zero.
    CHECK(core::exposure_from_ev100(-1000.0F) == core::exposure_from_ev100(core::kMinEv100));
    CHECK(core::exposure_from_ev100(1000.0F) == core::exposure_from_ev100(core::kMaxEv100));
    CHECK(std::isfinite(core::exposure_from_ev100(-1000.0F)));
    CHECK(core::exposure_from_ev100(1000.0F) > 0.0F);
}

TEST_CASE("Scene::load migrates a version 1 file and a re-save keeps the current light units",
          "[scene][migration]") {
    const auto path = temp_scene_path("v1_load");
    write_json(path, version_1_document());
    Scene loaded;
    REQUIRE(loaded.load(path));
    CHECK(loaded.exposure() == ExposureSettings{.ev100 = 15.0F});
    CHECK_FALSE(loaded.sky().has_value());
    REQUIRE(loaded.environment().has_value());
    CHECK(loaded.environment()->intensity == static_cast<float>(1.5 * kK));

    // The malformed light (id 3) is skipped by the loader as in version 1; the others carry the
    // migrated intensity (the absent one the new default).
    std::vector<float> intensities;
    for (const Light& light : lights_of(loaded)) {
        intensities.push_back(light.intensity);
    }
    std::ranges::sort(intensities);
    REQUIRE(intensities.size() == 3);
    CHECK(intensities[0] == static_cast<float>(0.6 * kK));
    CHECK(intensities[1] == aurore::world::default_light(LightType::Point).intensity);
    CHECK(intensities[2] == static_cast<float>(6.0 * kK));

    REQUIRE(loaded.save(path));
    const nlohmann::json resaved = read_json(path);
    CHECK(resaved.at("version") == scene_io::kSceneFileVersion);
    CHECK_FALSE(resaved.contains("fog"));
    CHECK(resaved.at("exposure").at("ev100") == 15.0);
    Scene again;
    REQUIRE(again.load(path));
    std::filesystem::remove(path);
    CHECK(again.environment() == loaded.environment());
    std::vector<float> again_intensities;
    for (const Light& light : lights_of(again)) {
        again_intensities.push_back(light.intensity);
    }
    std::ranges::sort(again_intensities);
    CHECK(again_intensities == intensities);
}

TEST_CASE("Scene::load refuses a version it cannot read", "[scene][migration]") {
    for (const int version : {0, scene_io::kSceneFileVersion + 1}) {
        CAPTURE(version);
        const auto path = temp_scene_path("bad_version");
        write_json(path, {{"version", version}, {"entities", nlohmann::json::array()}});
        Scene loaded;
        CHECK_FALSE(loaded.load(path));
        std::filesystem::remove(path);
    }
}

TEST_CASE("the exposure and the sky round-trip through the scene file", "[scene][sky][exposure]") {
    Scene original;
    original.registry().emplace<Transform>(original.registry().create(), Transform{});
    original.set_exposure({.ev100 = 12.25F});
    original.set_sky(SkySettings{.aerosol_density = 2.5F, .ground_albedo = {0.1F, 0.3F, 0.7F}});

    const auto path = temp_scene_path("sky_round_trip");
    REQUIRE(original.save(path));
    const nlohmann::json written = read_json(path);
    CHECK(written.at("version") == scene_io::kSceneFileVersion);
    CHECK(written.at("exposure").at("ev100") == 12.25);
    REQUIRE(written.contains("sky"));
    CHECK(written.at("sky").at("aerosol_density") == 2.5);

    Scene loaded;
    REQUIRE(loaded.load(path));
    std::filesystem::remove(path);
    CHECK(loaded.exposure() == original.exposure());
    CHECK(loaded.sky() == original.sky()); // the floats come back bit for bit

    // A scene without a sky saves no `sky` key and loading it clears a sky.
    Scene plain;
    plain.registry().emplace<Transform>(plain.registry().create(), Transform{});
    REQUIRE(plain.save(path));
    CHECK_FALSE(read_json(path).contains("sky"));
    REQUIRE(loaded.load(path));
    std::filesystem::remove(path);
    CHECK_FALSE(loaded.sky().has_value());
    CHECK(loaded.exposure() == ExposureSettings{});
}

TEST_CASE("absent exposure and sky members take their defaults", "[scene][sky][exposure]") {
    const auto path = temp_scene_path("sky_defaults");
    write_json(path, {{"version", 2},
                      {"entities", nlohmann::json::array()},
                      {"exposure", nlohmann::json::object()},
                      {"sky", nlohmann::json::object()}});
    Scene loaded;
    loaded.set_exposure({.ev100 = 3.0F});
    REQUIRE(loaded.load(path));
    CHECK(loaded.exposure() == ExposureSettings{});
    REQUIRE(loaded.sky().has_value());
    CHECK(*loaded.sky() == SkySettings{});

    // A version 2 file without the keys: the default exposure and no sky.
    write_json(path, {{"version", 2}, {"entities", nlohmann::json::array()}});
    loaded.set_exposure({.ev100 = 3.0F});
    REQUIRE(loaded.load(path));
    std::filesystem::remove(path);
    CHECK(loaded.exposure() == ExposureSettings{});
    CHECK_FALSE(loaded.sky().has_value());
}

TEST_CASE("a malformed exposure or sky entry is cleared and the scene still loads",
          "[scene][sky][exposure]") {
    const std::vector<nlohmann::json> bad_exposure = {
        "bright",
        15,
        nlohmann::json::array(),
        {{"ev100", "15"}},
        {{"ev100", nullptr}},
        {{"ev100", true}},
        {{"ev100", -20.5}},
        {{"ev100", 40.5}},
    };
    const std::vector<nlohmann::json> bad_sky = {
        "earth",
        1,
        nlohmann::json::array(),
        {{"aerosol_density", -0.5}},
        {{"aerosol_density", "thick"}},
        {{"ground_albedo", {0.1, 0.2}}},
        {{"ground_albedo", {0.1, 0.2, 1.5}}},
        {{"ground_albedo", {0.1, -0.2, 0.3}}},
        {{"ground_albedo", {0.1, "grey", 0.3}}},
        {{"ground_albedo", 0.3}},
    };
    const auto path = temp_scene_path("sky_malformed");
    const nlohmann::json entity = {
        {"id", 0}, {"parent_ref", nullptr}, {"components", {{"Transform", transform_json()}}}};
    for (const nlohmann::json& value : bad_exposure) {
        CAPTURE(value.dump());
        CHECK_FALSE(scene_io::exposure_settings_from_json(value).settings.has_value());
        CHECK_FALSE(scene_io::exposure_settings_from_json(value).error.empty());
        write_json(path, {{"version", 2}, {"entities", {entity}}, {"exposure", value}});
        Scene loaded;
        loaded.set_exposure({.ev100 = 3.0F});
        CHECK(loaded.load(path));
        CHECK(loaded.exposure() == ExposureSettings{});
        std::size_t count = 0;
        for (auto [e, t] : aurore::ecs::View<Transform>(loaded.registry())) {
            (void)e;
            (void)t;
            ++count;
        }
        CHECK(count == 1);
    }
    for (const nlohmann::json& value : bad_sky) {
        CAPTURE(value.dump());
        CHECK_FALSE(scene_io::sky_settings_from_json(value).settings.has_value());
        CHECK_FALSE(scene_io::sky_settings_from_json(value).error.empty());
        write_json(path, {{"version", 2}, {"entities", {entity}}, {"sky", value}});
        Scene loaded;
        loaded.set_sky(SkySettings{});
        CHECK(loaded.load(path));
        CHECK_FALSE(loaded.sky().has_value());
    }
    std::filesystem::remove(path);
}

TEST_CASE("the repository scenes are saved at the current version and the default exposure",
          "[scene][migration][content]") {
    const std::filesystem::path scenes =
        std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes";
    for (const char* name : {"starter_scene.json", "character_course.json"}) {
        CAPTURE(name);
        const nlohmann::json root = read_json(scenes / name);
        CHECK(root.at("version") == scene_io::kSceneFileVersion);
        CHECK(root.at("exposure") ==
              scene_io::exposure_settings_to_json(ExposureSettings{.ev100 = 15.0F}));
        CHECK_FALSE(root.contains("sky")); // the sky scene is T003's
        CHECK_FALSE(root.contains("fog")); // the fog scene is 0036:T003's
        Scene loaded;
        REQUIRE(loaded.load(scenes / name));
        // Their sun is the fresh-light default, 0.6 K lux (version 1's 0.6 migrated).
        for (const Light& light : lights_of(loaded)) {
            if (light.type == LightType::Directional) {
                CHECK(light.intensity ==
                      aurore::world::default_light(LightType::Directional).intensity);
            }
        }
    }
}

TEST_CASE("the version 2 to 3 migration only bumps the version and drops a stray fog key",
          "[scene][migration][fog]") {
    const nlohmann::json v2 = scene_io::migrate_scene_v1_to_v2(version_1_document());
    nlohmann::json expected = v2;
    expected["version"] = 3;
    CHECK(scene_io::migrate_scene_v2_to_v3(v2) == expected);
    // A version 2 reader ignored any `fog` key, so it is not turned on by the migration.
    nlohmann::json with_fog = v2;
    with_fog["fog"] = {{"density", 0.5}};
    CHECK(scene_io::migrate_scene_v2_to_v3(with_fog) == expected);
    // The sky and exposure entries of version 2 are kept as they are.
    nlohmann::json with_sky = v2;
    with_sky["sky"] = {{"aerosol_density", 2.0}};
    with_sky["exposure"] = {{"ev100", 9.5}};
    nlohmann::json expected_sky = with_sky;
    expected_sky["version"] = 3;
    CHECK(scene_io::migrate_scene_v2_to_v3(with_sky) == expected_sky);
    // Only a version 2 document is accepted; the input is not modified.
    CHECK_THROWS_AS(scene_io::migrate_scene_v2_to_v3(version_1_document()), std::invalid_argument);
    CHECK_THROWS_AS(scene_io::migrate_scene_v2_to_v3(expected), std::invalid_argument);
    CHECK_THROWS_AS(scene_io::migrate_scene_v2_to_v3(nlohmann::json::array()),
                    std::invalid_argument);
    CHECK(v2.at("version") == 2);

    // Through Scene::load: a version 2 file with a stray fog loads and re-saves without fog.
    const auto path = temp_scene_path("v2_fog");
    write_json(
        path, {{"version", 2}, {"entities", nlohmann::json::array()}, {"fog", {{"density", 0.5}}}});
    Scene loaded;
    loaded.set_fog(FogSettings{});
    REQUIRE(loaded.load(path));
    CHECK_FALSE(loaded.fog().has_value());
    REQUIRE(loaded.save(path));
    const nlohmann::json resaved = read_json(path);
    std::filesystem::remove(path);
    CHECK(resaved.at("version") == scene_io::kSceneFileVersion);
    CHECK_FALSE(resaved.contains("fog"));
}

TEST_CASE("the fog round-trips through the scene file bit for bit", "[scene][fog]") {
    Scene original;
    original.registry().emplace<Transform>(original.registry().create(), Transform{});
    const FogSettings fog{.density = 0.035F,
                          .base_height = -1.25F,
                          .height_falloff = 0.3F,
                          .albedo = {0.9F, 0.85F, 0.8F},
                          .anisotropy = 0.6F,
                          .noise_strength = 0.75F,
                          .noise_scale = 12.5F,
                          .volumetric_distance = 96.0F};
    original.set_fog(fog);

    const auto path = temp_scene_path("fog_round_trip");
    REQUIRE(original.save(path));
    const nlohmann::json written = read_json(path);
    CHECK(written.at("version") == scene_io::kSceneFileVersion);
    REQUIRE(written.contains("fog"));
    CHECK(written.at("fog") == scene_io::fog_settings_to_json(fog));
    CHECK(written.at("fog").at("volumetric_distance") == 96.0);

    Scene loaded;
    REQUIRE(loaded.load(path));
    CHECK(loaded.fog() == original.fog()); // the floats come back bit for bit

    // A scene without fog saves no `fog` key and loading it clears a fog.
    Scene plain;
    plain.registry().emplace<Transform>(plain.registry().create(), Transform{});
    REQUIRE(plain.save(path));
    CHECK_FALSE(read_json(path).contains("fog"));
    REQUIRE(loaded.load(path));
    std::filesystem::remove(path);
    CHECK_FALSE(loaded.fog().has_value());
}

TEST_CASE("absent fog members take their defaults and the limits are accepted", "[scene][fog]") {
    const auto parsed = scene_io::fog_settings_from_json(nlohmann::json::object());
    REQUIRE(parsed.settings.has_value());
    CHECK(*parsed.settings == FogSettings{});
    CHECK(parsed.error.empty());

    const nlohmann::json limits = {{"density", 0.0},
                                   {"base_height", -500.0},
                                   {"height_falloff", 0.0},
                                   {"albedo", {0.0, 1.0, 0.5}},
                                   {"anisotropy", -0.99},
                                   {"noise_strength", 1.0},
                                   {"noise_scale", 0.001},
                                   {"wind", {-10.0, 0.0, 10.0}},
                                   {"volumetric_distance", 1000.0}};
    const auto at_limits = scene_io::fog_settings_from_json(limits);
    REQUIRE(at_limits.settings.has_value());
    CHECK(at_limits.settings->anisotropy == -0.99F);
    CHECK(at_limits.settings->volumetric_distance == 1000.0F);
    CHECK(scene_io::fog_settings_from_json({{"volumetric_distance", 1.0}}).settings.has_value());
}

TEST_CASE("a malformed fog entry is cleared with the scene still loading", "[scene][fog]") {
    const std::vector<nlohmann::json> bad_fog = {
        "thick",
        0.02,
        nlohmann::json::array(),
        nullptr,
        {{"density", -0.01}},
        {{"density", "0.02"}},
        {{"base_height", true}},
        {{"height_falloff", -0.1}},
        {{"albedo", {0.5, 0.5}}},
        {{"albedo", {0.5, 1.5, 0.5}}},
        {{"albedo", {0.5, -0.5, 0.5}}},
        {{"albedo", 0.5}},
        {{"anisotropy", 0.995}},
        {{"anisotropy", -1.0}},
        {{"noise_strength", 1.5}},
        {{"noise_strength", -0.1}},
        {{"noise_scale", 0.0}},
        {{"noise_scale", -2.0}},
        {{"volumetric_distance", 0.5}},
        {{"volumetric_distance", 1000.5}},
        {{"volumetric_distance", nullptr}},
    };
    const auto path = temp_scene_path("fog_malformed");
    const nlohmann::json entity = {
        {"id", 0}, {"parent_ref", nullptr}, {"components", {{"Transform", transform_json()}}}};
    for (const nlohmann::json& value : bad_fog) {
        CAPTURE(value.dump());
        const auto parsed = scene_io::fog_settings_from_json(value);
        CHECK_FALSE(parsed.settings.has_value());
        CHECK_FALSE(parsed.error.empty());
        write_json(path, {{"version", 3}, {"entities", {entity}}, {"fog", value}});
        Scene loaded;
        loaded.set_fog(FogSettings{});
        CHECK(loaded.load(path));
        CHECK_FALSE(loaded.fog().has_value());
        std::size_t count = 0;
        for (auto [e, t] : aurore::ecs::View<Transform>(loaded.registry())) {
            (void)e;
            (void)t;
            ++count;
        }
        CHECK(count == 1);
    }
    std::filesystem::remove(path);
}
