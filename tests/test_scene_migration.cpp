// 0035:T001b (ADR-0033 sections 5 and 6): scene format version 2, the pure version 1 to 2
// migration (relative intensities times K = 1.2 * 2^15 and an EV100 of 15, so the exposure cancels
// K), the optional `exposure` and `sky` root entries and the repository scenes at version 2.
#include <aurore/core/light_units.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/scene.hpp>
#include <aurore/scene/scene_migration.hpp>
#include <aurore/scene/sky_settings.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

using aurore::ecs::Light;
using aurore::ecs::LightType;
using aurore::ecs::Transform;
using aurore::scene::ExposureSettings;
using aurore::scene::Scene;
using aurore::scene::SkySettings;
using Catch::Approx;
namespace core = aurore::core;
namespace scene = aurore::scene;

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
    const nlohmann::json v2 = scene::migrate_scene_v1_to_v2(v1);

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
    CHECK(scene::migrate_scene_v1_to_v2(with_sky) == expected);
    // The input is not modified (a pure function of its argument).
    CHECK(v1 == version_1_document());
}

TEST_CASE("the migration refuses a document that is not version 1, and the chain reads 1 and 2",
          "[scene][migration]") {
    nlohmann::json v2 = scene::migrate_scene_v1_to_v2(version_1_document());
    CHECK_THROWS_AS(scene::migrate_scene_v1_to_v2(v2), std::invalid_argument);
    CHECK(scene::migrate_scene_document(v2) == v2); // the current version is unchanged
    CHECK(scene::migrate_scene_document(version_1_document()) == v2);
    CHECK(scene::kSceneFileVersion == 2);

    for (const nlohmann::json& bad :
         {nlohmann::json{{"version", 0}, {"entities", nlohmann::json::array()}},
          nlohmann::json{{"version", 3}, {"entities", nlohmann::json::array()}},
          nlohmann::json{{"version", "1"}, {"entities", nlohmann::json::array()}},
          nlohmann::json{{"version", 1.5}, {"entities", nlohmann::json::array()}},
          nlohmann::json{{"entities", nlohmann::json::array()}}, nlohmann::json::array()}) {
        CAPTURE(bad.dump());
        CHECK_THROWS_AS(scene::migrate_scene_document(bad), std::invalid_argument);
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
    CHECK(aurore::ecs::default_light(LightType::Directional).intensity ==
          Approx(0.6F * core::kRelativeIntensityScale));
    CHECK(aurore::ecs::default_light(LightType::Point).intensity ==
          Approx(6.0F * core::kRelativeIntensityScale));
    CHECK(scene::EnvironmentSettings{}.intensity == core::kRelativeIntensityScale);
    // exposure_from_ev100: one stop halves it; a non-finite EV100 is the default.
    CHECK(core::exposure_from_ev100(16.0F) == Approx(exposure * 0.5F));
    CHECK(core::exposure_from_ev100(std::numeric_limits<float>::quiet_NaN()) == exposure);
    // A finite EV100 is clamped to the authorable range, so the multiplier is finite and non-zero.
    CHECK(core::exposure_from_ev100(-1000.0F) == core::exposure_from_ev100(core::kMinEv100));
    CHECK(core::exposure_from_ev100(1000.0F) == core::exposure_from_ev100(core::kMaxEv100));
    CHECK(std::isfinite(core::exposure_from_ev100(-1000.0F)));
    CHECK(core::exposure_from_ev100(1000.0F) > 0.0F);
}

TEST_CASE("Scene::load migrates a version 1 file and a re-save is version 2 without scaling twice",
          "[scene][migration]") {
    const auto path = temp_scene_path("v1_load");
    write_json(path, version_1_document());
    Scene loaded;
    REQUIRE_NOTHROW(loaded.load(path));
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
    CHECK(intensities[1] == aurore::ecs::default_light(LightType::Point).intensity);
    CHECK(intensities[2] == static_cast<float>(6.0 * kK));

    loaded.save(path);
    const nlohmann::json resaved = read_json(path);
    CHECK(resaved.at("version") == 2);
    CHECK(resaved.at("exposure").at("ev100") == 15.0);
    Scene again;
    again.load(path);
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
    for (const int version : {0, 3}) {
        CAPTURE(version);
        const auto path = temp_scene_path("bad_version");
        write_json(path, {{"version", version}, {"entities", nlohmann::json::array()}});
        Scene loaded;
        CHECK_THROWS_AS(loaded.load(path), std::runtime_error);
        std::filesystem::remove(path);
    }
}

TEST_CASE("the exposure and the sky round-trip through the scene file", "[scene][sky][exposure]") {
    Scene original;
    original.registry().emplace<Transform>(original.registry().create(), Transform{});
    original.set_exposure({.ev100 = 12.25F});
    original.set_sky(SkySettings{.aerosol_density = 2.5F, .ground_albedo = {0.1F, 0.3F, 0.7F}});

    const auto path = temp_scene_path("sky_round_trip");
    original.save(path);
    const nlohmann::json written = read_json(path);
    CHECK(written.at("version") == 2);
    CHECK(written.at("exposure") == nlohmann::json{{"ev100", 12.25}});
    REQUIRE(written.contains("sky"));
    CHECK(written.at("sky").at("aerosol_density") == 2.5);

    Scene loaded;
    loaded.load(path);
    std::filesystem::remove(path);
    CHECK(loaded.exposure() == original.exposure());
    CHECK(loaded.sky() == original.sky()); // the floats come back bit for bit

    // A scene without a sky saves no `sky` key and loading it clears a sky.
    Scene plain;
    plain.registry().emplace<Transform>(plain.registry().create(), Transform{});
    plain.save(path);
    CHECK_FALSE(read_json(path).contains("sky"));
    loaded.load(path);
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
    loaded.load(path);
    CHECK(loaded.exposure() == ExposureSettings{});
    REQUIRE(loaded.sky().has_value());
    CHECK(*loaded.sky() == SkySettings{});

    // A version 2 file without the keys: the default exposure and no sky.
    write_json(path, {{"version", 2}, {"entities", nlohmann::json::array()}});
    loaded.set_exposure({.ev100 = 3.0F});
    loaded.load(path);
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
        CHECK_FALSE(scene::exposure_settings_from_json(value).settings.has_value());
        CHECK_FALSE(scene::exposure_settings_from_json(value).error.empty());
        write_json(path, {{"version", 2}, {"entities", {entity}}, {"exposure", value}});
        Scene loaded;
        loaded.set_exposure({.ev100 = 3.0F});
        CHECK_NOTHROW(loaded.load(path));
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
        CHECK_FALSE(scene::sky_settings_from_json(value).settings.has_value());
        CHECK_FALSE(scene::sky_settings_from_json(value).error.empty());
        write_json(path, {{"version", 2}, {"entities", {entity}}, {"sky", value}});
        Scene loaded;
        loaded.set_sky(SkySettings{});
        CHECK_NOTHROW(loaded.load(path));
        CHECK_FALSE(loaded.sky().has_value());
    }
    std::filesystem::remove(path);
}

TEST_CASE("the repository scenes are saved as version 2 at the default exposure",
          "[scene][migration][content]") {
    const std::filesystem::path scenes =
        std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR) / "Assets" / "Scenes";
    for (const char* name : {"starter_scene.json", "character_course.json"}) {
        CAPTURE(name);
        const nlohmann::json root = read_json(scenes / name);
        CHECK(root.at("version") == scene::kSceneFileVersion);
        CHECK(root.at("exposure") == nlohmann::json{{"ev100", 15.0}});
        CHECK_FALSE(root.contains("sky")); // the sky scene is T003's
        Scene loaded;
        REQUIRE_NOTHROW(loaded.load(scenes / name));
        // Their sun is the fresh-light default, 0.6 K lux (version 1's 0.6 migrated).
        for (const Light& light : lights_of(loaded)) {
            if (light.type == LightType::Directional) {
                CHECK(light.intensity ==
                      aurore::ecs::default_light(LightType::Directional).intensity);
            }
        }
    }
}
