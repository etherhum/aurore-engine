// 0055:T001 (ADR-0059): authoring of the time of day, its commands, and the sun that follows it,
// without a window.
#include <aurore/core/math.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/time_of_day.hpp>
#include <aurore/world/world_transform.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <glm/geometric.hpp>
#include <limits>
#include <optional>

#include "../editor/command_registry.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/light_feed.hpp"
#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/time_authoring.hpp"

using namespace aurore;
using Catch::Approx;
using world::TimeOfDay;

namespace {

struct Fixture {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;

    ecs::Entity add_light(world::LightType type, const world::Transform& transform = {}) {
        const ecs::Entity entity = scene.registry().create();
        scene.registry().emplace<world::Transform>(entity, transform);
        scene.registry().emplace<world::Light>(entity, world::Light{.type = type});
        return entity;
    }
};

} // namespace

TEST_CASE("a time of day is given, edited and taken away with undo", "[editor][time]") {
    Fixture f;
    editor::enable_scene_time_of_day(f.scene, f.history, true);
    CHECK(f.scene.time_of_day() == TimeOfDay{});
    editor::enable_scene_time_of_day(f.scene, f.history, true); // already there
    CHECK(f.history.undo_count() == 1);

    // One drag is one step.
    f.history.begin_environment_edit(f.scene.registry());
    for (const float hour : {13.0F, 15.0F, 18.5F}) {
        editor::set_scene_time_of_day(f.scene, f.history, TimeOfDay{.hour = hour});
    }
    f.history.end_environment_edit();
    CHECK(f.history.undo_count() == 2);
    CHECK(f.scene.time_of_day()->hour == 18.5F);

    editor::set_scene_time_of_day(f.scene, f.history,
                                  TimeOfDay{.hour = std::numeric_limits<float>::quiet_NaN()});
    CHECK(f.scene.time_of_day()->hour == 18.5F);
    editor::enable_scene_time_of_day(f.scene, f.history, false);
    CHECK_FALSE(f.scene.time_of_day().has_value());

    REQUIRE(f.history.undo(f.scene, f.selection));
    CHECK(f.scene.time_of_day()->hour == 18.5F);
    REQUIRE(f.history.undo(f.scene, f.selection));
    CHECK(f.scene.time_of_day() == TimeOfDay{});
    REQUIRE(f.history.undo(f.scene, f.selection));
    CHECK_FALSE(f.scene.time_of_day().has_value());
    REQUIRE(f.history.redo(f.scene, f.selection));
    CHECK(f.scene.time_of_day() == TimeOfDay{});
}

TEST_CASE("the numbers of a time of day are brought into the range of the scene file",
          "[editor][time]") {
    Fixture f;
    editor::set_scene_time_of_day(f.scene, f.history,
                                  TimeOfDay{.hour = 30.0F,
                                            .day_minutes = 0.0F,
                                            .noon_elevation_degrees = 120.0F,
                                            .moon_phase = -1.0F});
    CHECK(f.scene.time_of_day() == TimeOfDay{.hour = 24.0F,
                                             .day_minutes = world::kMinDayMinutes,
                                             .noon_elevation_degrees = 90.0F,
                                             .moon_phase = 0.0F});
}

TEST_CASE("the commands set and remove the time of day", "[editor][time]") {
    Fixture f;
    editor::CommandRegistry commands;
    editor::register_time_commands(
        commands, [&]() -> scene_io::Scene& { return f.scene; },
        [&]() -> editor::EditHistory& { return f.history; });
    CHECK(commands.run("time.remove").status == editor::CommandStatus::Refused);
    CHECK(commands.run("time.set", {{"hour", 18.4}}).message == "Time of day: 18:24");
    CHECK(commands.run("time.set", {{"passes", false}}).ok());
    CHECK(f.scene.time_of_day() == TimeOfDay{.hour = 18.4F, .passes = false});
    CHECK(commands.run("time.set", {{"hour", 25}}).status == editor::CommandStatus::Failed);
    CHECK(f.history.undo_count() == 2);
    CHECK(commands.run("time.remove").ok());
    CHECK_FALSE(f.scene.time_of_day().has_value());
}

TEST_CASE("an hour reads as hours and minutes", "[editor][time]") {
    CHECK(editor::hour_text(0.0) == "00:00");
    CHECK(editor::hour_text(6.5) == "06:30");
    CHECK(editor::hour_text(double{18.4F}) == "18:24");
    CHECK(editor::hour_text(23.9999999) == "00:00");
}

TEST_CASE("the sun follows the hour, and its entity keeps the rotation that it was given",
          "[editor][time][lights]") {
    Fixture f;
    ecs::Registry& registry = f.scene.registry();
    f.add_light(world::LightType::Point);
    const ecs::Entity sun = f.add_light(world::LightType::Directional);
    f.add_light(world::LightType::Directional);
    world::propagate_world_transforms(registry);
    const core::Mat4 placed = registry.get<world::WorldTransform>(sun).matrix;
    editor::LightFeed still;
    editor::collect_light_feed(registry, still);
    CHECK_FALSE(still.turned_sun.has_value());

    const auto direction = [](const editor::LightFeed& feed, std::size_t light) {
        const float* const vector = feed.lights.at(light).position_or_direction;
        return core::Vec3{vector[0], vector[1], vector[2]};
    };
    const TimeOfDay time{};
    for (const double hour : {0.0, 9.0, 18.0}) {
        CAPTURE(hour);
        editor::LightFeed feed;
        editor::collect_light_feed(registry, feed, world::sun_rotation(time, hour));
        REQUIRE(feed.turned_sun.has_value());
        CHECK(feed.turned_sun->entity == sun);
        CHECK(glm::length(direction(feed, 1) + world::direction_to_sun(time, hour)) < 1.0e-5F);
        CHECK(direction(feed, 2) == direction(still, 2));
        CHECK(registry.get<world::WorldTransform>(sun).matrix == placed);
    }
    registry.destroy(sun);
    editor::LightFeed next;
    editor::collect_light_feed(registry, next, world::sun_rotation(time, 9.0));
    CHECK(next.turned_sun->entity != sun);
}

TEST_CASE("Play starts at the authored hour, passes, and leaves the scene's hour alone",
          "[editor][time][play]") {
    Fixture f;
    const TimeOfDay time{.hour = 17.0F, .day_minutes = 4.0F}; // 10 s are an hour
    f.scene.set_time_of_day(time);
    const editor::RuntimeCopy copy = editor::copy_scene_for_play(f.scene);
    CHECK(copy.scene->time_of_day() == time);
    CHECK(editor::scene_hour(*copy.scene, 0.0) == 17.0);
    CHECK(editor::scene_hour(*copy.scene, 25.0).value() == Approx(19.5));
    CHECK(editor::scene_hour(f.scene) == 17.0);
    f.scene.set_time_of_day(std::nullopt);
    CHECK_FALSE(editor::scene_hour(f.scene, 25.0).has_value());
}
