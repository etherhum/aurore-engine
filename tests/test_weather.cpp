// 0052:T002 (ADR-0055 Decisions 7 and 8): the conditions of a weather over time, and the clouds and
// the weather in the scene file (version 7). 0053:T001 (ADR-0056 Decision 7) adds the particles, in
// the scene and in each weather state (version 8).

#include <aurore/scene_io/cloud_settings.hpp>
#include <aurore/scene_io/particle_settings.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_io/scene_migration.hpp>
#include <aurore/scene_io/sky_settings.hpp>
#include <aurore/scene_io/weather.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/fields.hpp>
#include <aurore/world/weather.hpp>

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "log_capture.hpp"
#include "test_scratch.hpp"

namespace scene_io = aurore::scene_io;
namespace world = aurore::world;
using nlohmann::json;
using world::Weather;
using world::WeatherConditions;

namespace {

Weather three_states() {
    WeatherConditions clear;
    clear.clouds.low_coverage = 0.0F;
    clear.fog.density = 0.0F;
    WeatherConditions overcast{
        .clouds = {.low_coverage = 0.95F, .low_kind = 0.1F, .high_coverage = 0.7F, .density = 0.1F},
        .fog = {.density = 0.03F, .albedo = {0.8F, 0.85F, 0.9F}},
        .wind = {.velocity = {-6.0F, 0.0F, 3.0F}, .gustiness = 0.8F},
        .particles = {.rain = 1.0F, .leaf_color_first = {0.5F, 0.2F, 0.1F}}};
    WeatherConditions scattered;
    scattered.particles.dust = 0.5F;
    scattered.particles.leaves = 0.25F;
    scattered.clouds.thin_coverage = 0.6F;
    return {.states = {{.name = "Clear", .conditions = clear},
                       {.name = "Overcast", .conditions = overcast},
                       {.name = "Scattered", .conditions = scattered}},
            .current = 2,
            .sequence = {{.state = 0, .hold = 10.0F, .transition = 5.0F},
                         {.state = 1, .hold = 0.0F, .transition = 4.0F},
                         {.state = 2, .hold = 3.0F, .transition = 8.0F}}};
}

// The largest change of a number between two conditions, as a part of what its three states span.
template <typename Owner>
float largest_change(const Weather& weather, Owner WeatherConditions::* part, WeatherConditions a,
                     WeatherConditions b) {
    float largest = 0.0F;
    for (const world::Field<Owner>& field : world::fields_of<Owner>()) {
        const auto before = world::field_numbers(field, a.*part);
        const auto after = world::field_numbers(field, b.*part);
        for (std::size_t i = 0; i < before.size(); ++i) {
            float low = std::numeric_limits<float>::infinity();
            float high = -low;
            for (world::WeatherState state : weather.states) {
                const float number = world::field_numbers(field, state.conditions.*part)[i];
                low = std::min(low, number);
                high = std::max(high, number);
            }
            CHECK(after[i] >= low);
            CHECK(after[i] <= high);
            if (high > low) {
                largest = std::max(largest, std::abs(after[i] - before[i]) / (high - low));
            }
        }
    }
    return largest;
}

std::filesystem::path scene_path() {
    std::filesystem::create_directories(aurore::test::process_scratch_root());
    return aurore::test::process_scratch_root() / "weather.json";
}

json read_json(const std::filesystem::path& path) {
    std::ifstream file(path);
    return json::parse(file);
}

void write_json(const std::filesystem::path& path, const json& root) {
    std::ofstream file(path);
    file << root.dump(2);
}

json scene_json(int version) {
    json entity = {{"id", 0},
                   {"parent_ref", nullptr},
                   {"guid", "0000000000000001"},
                   {"components",
                    {{"Transform",
                      {{"position", {0.0, 1.0, 0.0}},
                       {"rotation", {1.0, 0.0, 0.0, 0.0}},
                       {"scale", {1.0, 1.0, 1.0}}}}}}};
    return {{"version", version},
            {"entities", json::array({std::move(entity)})},
            {"exposure", {{"ev100", 12.0}}},
            {"wind", {{"velocity", {2.0, 0.0, 0.0}}, {"gustiness", 0.5}}}};
}

} // namespace

TEST_CASE("a weather without a sequence stays in its current state", "[world][weather]") {
    Weather weather = three_states();
    weather.sequence.clear();
    CHECK(world::weather_is_valid(weather));
    CHECK(world::weather_at(weather, 0.0) == weather.states[2].conditions);
    CHECK(world::weather_at(weather, 1.0e6) == weather.states[2].conditions);

    CHECK_FALSE(world::weather_is_valid({}));
    weather.current = 3;
    CHECK_FALSE(world::weather_is_valid(weather));
    weather = three_states();
    weather.sequence[1].state = 3;
    CHECK_FALSE(world::weather_is_valid(weather));
}

TEST_CASE("the ready weather has six states within what the fields offer, and one volume of fog",
          "[world][weather]") {
    Weather weather = world::ready_weather();
    CHECK(world::weather_is_valid(weather));
    CHECK(weather.sequence.empty());
    std::vector<std::string> names;
    const auto within = []<typename Owner>(Owner& owner) {
        for (const world::Field<Owner>& field : world::fields_of<Owner>()) {
            for (const float number : world::field_numbers(field, owner)) {
                CAPTURE(field.name, number);
                CHECK(number >= std::max(field.valid.low, field.offered.low));
                CHECK(number <= std::min(field.valid.high, field.offered.high));
            }
        }
    };
    const world::FogSettings fog = weather.states[0].conditions.fog;
    for (world::WeatherState& state : weather.states) {
        CAPTURE(state.name);
        names.push_back(state.name);
        within(state.conditions.clouds);
        within(state.conditions.fog);
        within(state.conditions.wind);
        within(state.conditions.particles);
        // A change of these would move the noise far from the origin, and the gusts.
        CHECK(state.conditions.fog.noise_scale == fog.noise_scale);
        CHECK(state.conditions.fog.volumetric_distance == fog.volumetric_distance);
        CHECK(state.conditions.wind.velocity[0] > 0.0F);
        CHECK(state.conditions.wind.velocity[2] == 0.0F);
    }
    CHECK(names == std::vector<std::string>{"Clear", "Few clouds", "Scattered", "Overcast",
                                            "Stormy", "Snow"});
    CHECK(weather.states[4].conditions.particles.rain > 0.0F);
    CHECK(weather.states[5].conditions.particles.snow > 0.0F);
}

TEST_CASE("a sequence holds each state, changes to the next one and starts again",
          "[world][weather]") {
    const Weather weather = three_states(); // 10 + 5, 0 + 4 and 3 + 8 seconds
    const auto state = [&](std::size_t i) { return weather.states[i].conditions; };
    for (const double start : {0.0, 30.0, 3000.0}) {
        CAPTURE(start);
        CHECK(world::weather_at(weather, start) == state(0));
        CHECK(world::weather_at(weather, start + 10.0) == state(0));
        CHECK(world::weather_at(weather, start + 15.0) == state(1));
        CHECK(world::weather_at(weather, start + 19.0) == state(2));
        CHECK(world::weather_at(weather, start + 22.0) == state(2));
        // Halfway in time is halfway in every number.
        const WeatherConditions middle = world::weather_at(weather, start + 12.5);
        CHECK(middle.clouds.low_coverage == std::lerp(0.0F, 0.95F, 0.5F));
        CHECK(middle.fog.density == std::lerp(0.0F, 0.03F, 0.5F));
        CHECK(middle.wind.velocity[0] == std::lerp(1.0F, -6.0F, 0.5F));
        CHECK(middle.particles.rain == 0.5F);
        // The same time gives the same weather.
        CHECK(world::weather_at(weather, start + 12.5) == middle);
    }
    CHECK(world::weather_at(weather, -5.0) == state(0));
    CHECK(world::weather_at(weather, std::numeric_limits<double>::quiet_NaN()) == state(0));
}

TEST_CASE("the weather is continuous over a whole sequence and its restart", "[world][weather]") {
    const Weather weather = three_states();
    constexpr double kStep = 0.01;
    // The fastest change, 4 s with a slope of 1.5 in its middle, moves 0.00375 of its range.
    constexpr float kLimit = 0.004F;
    WeatherConditions before = world::weather_at(weather, 0.0);
    float largest = 0.0F;
    for (int i = 1; i <= 3100; ++i) {
        const WeatherConditions now = world::weather_at(weather, i * kStep);
        largest =
            std::max({largest, largest_change(weather, &WeatherConditions::clouds, before, now),
                      largest_change(weather, &WeatherConditions::fog, before, now),
                      largest_change(weather, &WeatherConditions::wind, before, now),
                      largest_change(weather, &WeatherConditions::particles, before, now)});
        before = now;
    }
    CHECK(largest < kLimit);
    CHECK(largest > 0.0F);
}

TEST_CASE("the clouds, the particles and the weather survive a save and a load",
          "[scene][weather]") {
    scene_io::Scene original;
    original.registry().emplace<world::Transform>(original.registry().create());
    const world::CloudSettings clouds{.low_coverage = 0.3F,
                                      .low_kind = 0.9F,
                                      .low_base_height = 900.0F,
                                      .low_thickness = 2500.0F,
                                      .high_coverage = 0.2F,
                                      .high_kind = 0.35F,
                                      .high_base_height = 5100.0F,
                                      .high_thickness = 650.0F,
                                      .thin_coverage = 0.45F,
                                      .density = 0.07F};
    original.set_clouds(clouds);
    const world::ParticleSettings particles{.dust = 0.1F,
                                            .pollen = 0.2F,
                                            .leaves = 0.3F,
                                            .rain = 0.4F,
                                            .snow = 0.5F,
                                            .leaf_color_first = {0.6F, 0.7F, 0.8F},
                                            .leaf_color_second = {0.9F, 0.15F, 0.25F}};
    original.set_particles(particles);
    original.set_weather(three_states());

    const auto path = scene_path();
    REQUIRE(original.save(path));
    const json written = read_json(path);
    CHECK(written.at("version") == scene_io::kSceneFileVersion);
    CHECK(written.at("weather").at("states").at(1).at("name") == "Overcast");
    scene_io::Scene loaded;
    REQUIRE(loaded.load(path));
    CHECK(loaded.clouds() == clouds);
    CHECK(loaded.particles() == particles);
    CHECK(loaded.weather() == three_states());

    // A scene without them writes none, and loading it clears them.
    scene_io::Scene plain;
    plain.registry().emplace<world::Transform>(plain.registry().create());
    REQUIRE(plain.save(path));
    CHECK_FALSE(read_json(path).contains("clouds"));
    CHECK_FALSE(read_json(path).contains("particles"));
    CHECK_FALSE(read_json(path).contains("weather"));
    REQUIRE(loaded.load(path));
    CHECK_FALSE(loaded.clouds().has_value());
    CHECK(loaded.particles() == world::ParticleSettings{});
    CHECK_FALSE(loaded.weather().has_value());
}

TEST_CASE("a version 6 scene loads unchanged, without clouds or weather",
          "[scene][weather][migration]") {
    json v6 = scene_json(6);
    json expected = v6;
    expected["version"] = 7;
    CHECK(scene_io::migrate_scene_v6_to_v7(v6) == expected);
    // Keys that a version 6 reader ignored.
    v6["clouds"] = {{"low_coverage", 0.9}};
    v6["weather"] = scene_io::weather_to_json(three_states());
    CHECK(scene_io::migrate_scene_v6_to_v7(v6) == expected);
    CHECK_THROWS_AS(scene_io::migrate_scene_v6_to_v7(expected), std::invalid_argument);

    const auto path = scene_path();
    write_json(path, v6);
    scene_io::Scene loaded;
    REQUIRE(loaded.load(path));
    CHECK_FALSE(loaded.clouds().has_value());
    CHECK_FALSE(loaded.weather().has_value());
    CHECK(loaded.wind().velocity[0] == 2.0F);
    REQUIRE(loaded.save(path));
    expected["version"] = scene_io::kSceneFileVersion;
    expected["exposure"] = scene_io::exposure_settings_to_json(loaded.exposure());
    CHECK(read_json(path) == expected);
}

TEST_CASE("a version 7 scene loads unchanged, with every amount of particles at 0",
          "[scene][weather][particles][migration]") {
    Weather weather = three_states();
    for (world::WeatherState& state : weather.states) {
        state.conditions.particles = {};
    }
    json v7 = scene_json(7);
    v7["weather"] = scene_io::weather_to_json(weather);
    for (json& state : v7["weather"]["states"]) {
        state.erase("particles");
    }
    json expected = v7;
    expected["version"] = 8;
    CHECK(scene_io::migrate_scene_v7_to_v8(v7) == expected);
    // Keys that a version 7 reader ignored.
    v7["particles"] = {{"rain", 1.0}};
    v7["weather"]["states"][1]["particles"] = "many";
    CHECK(scene_io::migrate_scene_v7_to_v8(v7) == expected);
    CHECK_THROWS_AS(scene_io::migrate_scene_v7_to_v8(expected), std::invalid_argument);

    const auto path = scene_path();
    write_json(path, v7);
    scene_io::Scene loaded;
    REQUIRE(loaded.load(path));
    CHECK(loaded.particles() == world::ParticleSettings{});
    CHECK(loaded.weather() == weather);
}

TEST_CASE("absent members of the clouds and the weather take their defaults", "[scene][weather]") {
    const auto clouds = scene_io::cloud_settings_from_json(json::object());
    CHECK(clouds.settings == world::CloudSettings{});
    const auto weather = scene_io::weather_from_json(
        {{"states", {{{"name", "Only"}}}}, {"sequence", {{{"state", 0}}}}});
    CHECK(weather.settings ==
          Weather{.states = {{.name = "Only", .conditions = {}}}, .sequence = {{}}});
}

TEST_CASE("a malformed clouds, particles or weather entry gives one warning and is dropped",
          "[scene][weather]") {
    const json good = scene_io::weather_to_json(three_states());
    const auto broken = [&](const char* pointer, json value) {
        json entry = good;
        entry[json::json_pointer(pointer)] = std::move(value);
        return std::pair<std::string, json>("weather", std::move(entry));
    };
    json nameless = good;
    nameless["states"][0].erase("name");
    json stateless = good;
    stateless["sequence"][0].erase("state");
    const std::vector<std::pair<std::string, json>> entries{
        {"clouds", "many"},
        {"clouds", {{"low_coverage", 1.5}}},
        {"clouds", {{"high_thickness", 10.0}}},
        {"clouds", {{"density", "thick"}}},
        {"particles", json::array()},
        {"particles", {{"rain", 1.5}}},
        {"particles", {{"dust", "much"}}},
        {"particles", {{"leaf_color_first", {0.1, 0.2}}}},
        {"particles", {{"leaf_color_second", {0.1, 0.2, -0.3}}}},
        {"weather", json::array()},
        {"weather", json::object()},
        {"weather", {{"states", json::array()}}},
        {"weather", nameless},
        {"weather", stateless},
        broken("/states/1", 3),
        broken("/states/1/clouds/low_kind", -0.5),
        broken("/states/1/fog/density", -1.0),
        broken("/states/1/wind/gustiness", 2.0),
        broken("/states/1/particles/snow", -1.0),
        broken("/current", 3),
        broken("/current", -1),
        broken("/current", 0.5),
        broken("/sequence", "daily"),
        broken("/sequence/0", 1),
        broken("/sequence/0/state", 3),
        broken("/sequence/0/hold", -1.0),
        broken("/sequence/0/transition", 0.5),
    };
    const auto path = scene_path();
    for (const auto& [key, entry] : entries) {
        CAPTURE(key, entry.dump());
        json root = scene_json(8);
        root["particles"] = {{"rain", 0.5}};
        root["clouds"] = scene_io::cloud_settings_to_json({});
        root["weather"] = good;
        root[key] = entry;
        write_json(path, root);
        const aurore::test::LogCapture log("Scene");
        scene_io::Scene loaded;
        REQUIRE(loaded.load(path));
        CHECK(log.count("Ignoring the ") == 1);
        CHECK(log.count("Ignoring the " + key + " entry") == 1);
        CHECK(loaded.clouds().has_value() == (key != "clouds"));
        CHECK(loaded.particles().rain == (key == "particles" ? 0.0F : 0.5F));
        CHECK(loaded.weather().has_value() == (key != "weather"));
        CHECK(loaded.exposure().ev100 == 12.0F);
    }
}
