// 0055:T001 (ADR-0059): the hour, the paths of sun and moon, and the time of day in the scene file.
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_io/scene_migration.hpp>
#include <aurore/scene_io/sky_settings.hpp>
#include <aurore/world/time_of_day.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>

#include "test_scratch.hpp"

using namespace aurore;
using Catch::Approx;
using world::TimeOfDay;

namespace {

void check_direction(const core::Vec3& actual, const core::Vec3& expected) {
    CAPTURE(actual.x, actual.y, actual.z);
    CHECK(glm::length(actual - expected) < 1.0e-5F);
}

const float kHalf = std::sqrt(0.5F);

} // namespace

TEST_CASE("the sun rises in the east, stands in the south at noon and sets in the west",
          "[world][time]") {
    const TimeOfDay time{.noon_elevation_degrees = 45.0F};
    check_direction(world::direction_to_sun(time, 6.0), {1.0F, 0.0F, 0.0F});
    check_direction(world::direction_to_sun(time, 12.0), {0.0F, kHalf, kHalf});
    check_direction(world::direction_to_sun(time, 18.0), {-1.0F, 0.0F, 0.0F});
    check_direction(world::direction_to_sun(time, 0.0), {0.0F, -kHalf, -kHalf});
    check_direction(world::direction_to_sun(time, 24.0), world::direction_to_sun(time, 0.0));
    // A quarter turn of north to the left moves noon from +Z to +X.
    const TimeOfDay turned{.noon_elevation_degrees = 45.0F, .north_degrees = 90.0F};
    check_direction(world::direction_to_sun(turned, 12.0), {kHalf, kHalf, 0.0F});
}

TEST_CASE(
    "a full moon stands opposite the sun, a new one beside it and a half one a quarter behind",
    "[world][time]") {
    for (const double hour : {0.0, 5.5, 12.0, 19.25}) {
        CAPTURE(hour);
        TimeOfDay time{.moon_phase = 0.5F};
        check_direction(world::direction_to_moon(time, hour), -world::direction_to_sun(time, hour));
        time.moon_phase = 0.0F;
        check_direction(world::direction_to_moon(time, hour), world::direction_to_sun(time, hour));
        time.moon_phase = 0.25F;
        check_direction(world::direction_to_moon(time, hour),
                        world::direction_to_sun(time, hour - 6.0));
    }
}

TEST_CASE("the light shines away from the sun and turns without a jump, also through the zenith",
          "[world][time]") {
    for (const float elevation : {5.0F, 55.0F, 90.0F}) {
        const TimeOfDay time{.noon_elevation_degrees = elevation, .north_degrees = 30.0F};
        constexpr int kSteps = 24 * 60;
        // One minute is a quarter of a degree, plus the rounding of floats.
        const float smallest = std::cos(glm::radians(0.27F / 2.0F));
        glm::quat before = world::sun_rotation(time, 0.0);
        for (int step = 1; step <= kSteps; ++step) {
            const double hour = 24.0 * step / kSteps;
            const glm::quat rotation = world::sun_rotation(time, hour);
            const core::Vec3 travels = rotation * core::Vec3{0.0F, 0.0F, -1.0F};
            REQUIRE(glm::length(travels + world::direction_to_sun(time, hour)) < 1.0e-5F);
            REQUIRE(std::abs(glm::dot(before, rotation)) > smallest);
            before = rotation;
        }
    }
}

TEST_CASE("the time passes from the authored hour and starts again after a day", "[world][time]") {
    TimeOfDay time{.hour = 18.0F, .day_minutes = 2.0F}; // 5 s are an hour
    CHECK(world::hour_at(time, 0.0) == 18.0);
    CHECK(world::hour_at(time, 5.0) == Approx(19.0));
    CHECK(world::hour_at(time, 30.0) == Approx(0.0).margin(1.0e-9));
    CHECK(world::hour_at(time, 120.0 * 1000.0) == Approx(18.0));
    CHECK(world::hour_at(time, -1.0) == 18.0);
    CHECK(world::hour_at(time, std::numeric_limits<double>::quiet_NaN()) == 18.0);
    CHECK(world::hour_at(time, std::numeric_limits<double>::infinity()) == 18.0);
    time.passes = false;
    CHECK(world::hour_at(time, 5.0) == 18.0);
    CHECK(world::hour_at({.hour = 24.0F}, 0.0) == 0.0);
}

TEST_CASE("the time of day and the adaptive exposure survive a save and a load", "[scene][time]") {
    const std::filesystem::path folder = test::process_scratch_root() / "time_of_day";
    std::filesystem::create_directories(folder);
    const TimeOfDay time{.hour = 6.3F,
                         .passes = false,
                         .day_minutes = 7.1F,
                         .noon_elevation_degrees = 33.3F,
                         .north_degrees = -12.7F,
                         .moon_phase = 0.1F};
    const world::ExposureSettings exposure{.ev100 = 11.1F,
                                           .adaptive = true,
                                           .min_ev100 = -3.3F,
                                           .max_ev100 = 13.7F,
                                           .compensation = -0.7F,
                                           .brighten_speed = 0.3F,
                                           .darken_speed = 5.1F};
    scene_io::Scene saved;
    saved.set_time_of_day(time);
    saved.set_exposure(exposure);
    REQUIRE(saved.save(folder / "time.json"));
    scene_io::Scene loaded;
    REQUIRE(loaded.load(folder / "time.json"));
    CHECK(loaded.time_of_day() == time);
    CHECK(loaded.exposure() == exposure);

    saved.set_time_of_day(std::nullopt);
    REQUIRE(saved.save(folder / "still.json"));
    REQUIRE(loaded.load(folder / "still.json"));
    CHECK_FALSE(loaded.time_of_day().has_value());
}

TEST_CASE("a version 10 scene keeps its sun and its exposure, whatever keys it ignored",
          "[scene][migration][time]") {
    const nlohmann::json document = {{"version", 10},
                                     {"entities", nlohmann::json::array()},
                                     {"exposure", {{"ev100", 12.5}, {"adaptive", true}}},
                                     {"time_of_day", {{"hour", 3.0}}}};
    CHECK(scene_io::migrate_scene_v10_to_v11(document) ==
          nlohmann::json{{"version", 11},
                         {"entities", nlohmann::json::array()},
                         {"exposure", {{"ev100", 12.5}}}});
    CHECK_THROWS_AS(scene_io::migrate_scene_v10_to_v11({{"version", 9}}), std::invalid_argument);
    CHECK_THROWS_AS(scene_io::migrate_scene_v10_to_v11(nlohmann::json::array()),
                    std::invalid_argument);
}

TEST_CASE("a broken time of day or adaptive exposure names its cause", "[scene][time]") {
    const auto time_error = [](const nlohmann::json& value) {
        const auto parsed = scene_io::time_of_day_from_json(value);
        CHECK_FALSE(parsed.settings.has_value());
        return parsed.error;
    };
    CHECK(time_error(3) == "the time_of_day entry is not an object");
    CHECK(time_error({{"hour", 24.5}}) == "the time_of_day hour is not a number in [0, 24]");
    CHECK(time_error({{"hour", "noon"}}) == "the time_of_day hour is not a number in [0, 24]");
    CHECK(time_error({{"passes", 1}}) == "the time_of_day passes is not a boolean");
    CHECK(time_error({{"day_minutes", 0.0}}).starts_with("the time_of_day day_minutes"));
    CHECK(time_error({{"moon_phase", -0.1}}).starts_with("the time_of_day moon_phase"));
    CHECK(scene_io::time_of_day_from_json(nlohmann::json::object()).settings == TimeOfDay{});

    const auto exposure_error = [](const nlohmann::json& value) {
        const auto parsed = scene_io::exposure_settings_from_json(value);
        CHECK_FALSE(parsed.settings.has_value());
        return parsed.error;
    };
    CHECK(exposure_error({{"adaptive", "yes"}}) == "the exposure adaptive is not a boolean");
    CHECK(exposure_error({{"darken_speed", 0.0}}).starts_with("the exposure darken_speed"));
    CHECK(exposure_error({{"min_ev100", 9.0}, {"max_ev100", 8.0}}) ==
          "the exposure min_ev100 is above its max_ev100");
}
