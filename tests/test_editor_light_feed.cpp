#include <aurore/ecs/name.hpp>
#include <aurore/lighting/cluster_config.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/world_transform.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <numbers>

#include "../editor/demo_scene.hpp"
#include "../editor/entity_name.hpp"
#include "../editor/light_feed.hpp"
#include "world_fields_support.hpp"

using aurore::ecs::Entity;
using aurore::editor::collect_light_feed;
using aurore::editor::light_count_text;
using aurore::editor::light_labels;
using aurore::editor::light_warning_text;
using aurore::editor::LightFeed;
using aurore::editor::LightSummary;
using aurore::scene_io::Scene;
using aurore::test::settle_fields;
using aurore::world::Light;
using aurore::world::LightType;
using aurore::world::Transform;
using Catch::Approx;

namespace {

constexpr float kHalfPi = std::numbers::pi_v<float> / 2.0F;

Entity add_light(Scene& scene, const Light& light, const Transform& transform = {}) {
    const Entity entity = scene.registry().create();
    scene.registry().emplace<Transform>(entity, transform);
    scene.registry().emplace<Light>(entity, light);
    return entity;
}

LightFeed feed_of(Scene& scene) {
    aurore::world::propagate_world_transforms(scene.registry());
    LightFeed feed;
    collect_light_feed(scene.registry(), feed);
    return feed;
}

constexpr auto kDirectional = static_cast<std::uint32_t>(aurore::lighting::LightType::Directional);
constexpr auto kPoint = static_cast<std::uint32_t>(aurore::lighting::LightType::Point);

} // namespace

TEST_CASE("A directional light points along its world -Z axis whatever its scale",
          "[editor][lights]") {
    Scene scene;
    // A quarter turn about +Y turns -Z into -X; the scale must not change the direction.
    add_light(scene, aurore::world::default_light(LightType::Directional),
              Transform{.position = {5.0F, 6.0F, 7.0F},
                        .rotation = glm::angleAxis(kHalfPi, glm::vec3(0.0F, 1.0F, 0.0F)),
                        .scale = {3.0F, 3.0F, 3.0F}});

    const LightFeed feed = feed_of(scene);

    REQUIRE(feed.lights.size() == 1);
    const auto& light = feed.lights[0];
    CHECK(light.type == kDirectional);
    CHECK(light.position_or_direction[0] == Approx(-1.0F).margin(1.0e-5F));
    CHECK(light.position_or_direction[1] == Approx(0.0F).margin(1.0e-5F));
    CHECK(light.position_or_direction[2] == Approx(0.0F).margin(1.0e-5F));
}

TEST_CASE("A point light sits at its world position under its parent and keeps color, intensity "
          "and range",
          "[editor][lights]") {
    Scene scene;
    const Entity parent = scene.registry().create();
    scene.registry().emplace<Transform>(
        parent, Transform{.position = {10.0F, 0.0F, 0.0F}, .scale = {2.0F, 2.0F, 2.0F}});
    Light point = aurore::world::default_light(LightType::Point);
    point.color = {0.25F, 0.5F, 0.75F};
    point.intensity = 4.5F;
    point.range = 7.0F;
    const Entity child = add_light(scene, point, Transform{.position = {1.0F, 2.0F, 3.0F}});
    scene.set_parent(child, parent);

    const LightFeed feed = feed_of(scene);

    REQUIRE(feed.lights.size() == 1);
    const auto& light = feed.lights[0];
    CHECK(light.type == kPoint);
    CHECK(light.position_or_direction[0] == Approx(12.0F));
    CHECK(light.position_or_direction[1] == Approx(4.0F));
    CHECK(light.position_or_direction[2] == Approx(6.0F));
    CHECK(light.color[0] == Approx(0.25F));
    CHECK(light.color[1] == Approx(0.5F));
    CHECK(light.color[2] == Approx(0.75F));
    CHECK(light.intensity == Approx(4.5F));
    CHECK(light.range == Approx(7.0F));
    CHECK(feed.point == 1);
    CHECK(feed.directional == 0);
}

TEST_CASE("Lights are fed in entity-index order whatever the storage order", "[editor][lights]") {
    Scene scene;
    Light first = aurore::world::default_light(LightType::Point);
    first.intensity = 1.0F;
    Light second = first;
    second.intensity = 2.0F;
    Light third = first;
    third.intensity = 3.0F;
    const Entity a = add_light(scene, first);
    add_light(scene, second);
    add_light(scene, third);
    // View iterates the smallest component pool: with more Transforms than Lights it is the Light
    // pool, in storage order, which is the case the sort exists for.
    for (int i = 0; i < 4; ++i) {
        scene.registry().emplace<Transform>(scene.registry().create(), Transform{});
    }

    // Removing `a`'s Light swaps the last one into its slot and re-adding appends: the storage
    // order becomes c, b, a while the entity-index order stays a, b, c.
    scene.registry().remove<Light>(a);
    scene.registry().emplace<Light>(a, first);

    const LightFeed feed = feed_of(scene);

    REQUIRE(feed.lights.size() == 3);
    CHECK(feed.lights[0].intensity == Approx(1.0F));
    CHECK(feed.lights[1].intensity == Approx(2.0F));
    CHECK(feed.lights[2].intensity == Approx(3.0F));
}

TEST_CASE("The sun is the lowest-index directional light and the others are only counted",
          "[editor][lights]") {
    Scene scene;
    Light unshadowed = aurore::world::default_light(LightType::Directional);
    unshadowed.cast_shadows = false;
    Light shadowed = aurore::world::default_light(LightType::Directional);
    shadowed.cast_shadows = true;
    add_light(scene, aurore::world::default_light(LightType::Point));
    add_light(scene, unshadowed);
    add_light(scene, shadowed);

    const LightFeed feed = feed_of(scene);

    CHECK(feed.directional == 2);
    CHECK(feed.point == 1);
    CHECK_FALSE(feed.sun_casts_shadows); // the first directional light decides, not the last
    CHECK(feed.lights.size() == 3);
}

TEST_CASE("A scene without lights feeds nothing", "[editor][lights]") {
    Scene scene;
    const Entity plain = scene.registry().create();
    scene.registry().emplace<Transform>(plain);

    const LightFeed feed = feed_of(scene);

    CHECK(feed.lights.empty());
    CHECK(feed.directional == 0);
    CHECK(feed.point == 0);
    CHECK(feed.unusable == 0);
    CHECK_FALSE(feed.sun_casts_shadows);
}

TEST_CASE("A light that has no world transform yet is left out without being called unusable",
          "[editor][lights]") {
    Scene scene;
    add_light(scene, aurore::world::default_light(LightType::Point));
    LightFeed feed;
    collect_light_feed(scene.registry(), feed); // before the first propagation

    CHECK(feed.lights.empty());
    CHECK(feed.unusable == 0);
}

TEST_CASE("A light with a corrupt value or a degenerate transform is skipped and counted",
          "[editor][lights]") {
    Scene scene;
    Light infinite = aurore::world::default_light(LightType::Point);
    infinite.intensity = std::numeric_limits<float>::infinity();
    Light negative = aurore::world::default_light(LightType::Point);
    negative.color = {-1.0F, 0.0F, 0.0F};
    add_light(scene, infinite);
    add_light(scene, negative);
    // A zero scale has no -Z axis to point along.
    add_light(scene, aurore::world::default_light(LightType::Directional),
              Transform{.scale = {0.0F, 0.0F, 0.0F}});
    add_light(scene, aurore::world::default_light(LightType::Point));

    const LightFeed feed = feed_of(scene);

    CHECK(feed.unusable == 3);
    REQUIRE(feed.lights.size() == 1);
    CHECK(feed.lights[0].type == kPoint);
    CHECK(feed.point == 1);
    CHECK(feed.directional == 0);
}

TEST_CASE("The demo scene's Sun is a named directional light that points downward",
          "[editor][lights]") {
    Scene scene;
    const Entity sun = aurore::editor::create_demo_sun(scene);

    REQUIRE(scene.registry().valid(sun));
    REQUIRE(scene.registry().has<aurore::ecs::Name>(sun));
    CHECK(scene.registry().get<aurore::ecs::Name>(sun).value == "Sun");
    REQUIRE(scene.registry().has<Light>(sun));
    const Light& light = scene.registry().get<Light>(sun);
    CHECK(light.type == LightType::Directional);
    CHECK(light.cast_shadows);
    CHECK(light.intensity == Approx(aurore::editor::kDemoSunIntensity));

    const LightFeed feed = feed_of(scene);
    REQUIRE(feed.lights.size() == 1);
    CHECK(feed.sun_casts_shadows);
    CHECK(feed.lights[0].position_or_direction[1] < -0.5F); // obliquely downward
    const auto& d = feed.lights[0].position_or_direction;
    CHECK(std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) == Approx(1.0F));
}

TEST_CASE("an edit of a light keeps every field in the range the scene loader accepts",
          "[editor][lights]") {
    Light light = aurore::world::default_light(LightType::Point);
    light.color = {-0.5F, std::numeric_limits<float>::quiet_NaN(), 2.5F};
    light.intensity = -3.0F;
    light.range = 0.0F;
    settle_fields(light);
    CHECK(light.color[0] == 0.0F);
    CHECK(light.color[1] == Light{}.color[1]);
    CHECK(light.color[2] == 2.5F); // HDR colors above 1 are legitimate
    CHECK(light.intensity == 0.0F);
    CHECK(light.range == aurore::world::kMinLightRange);

    // A range that is already fine is untouched, and so is one that no edit of a sun shows.
    light.range = 12.0F;
    settle_fields(light);
    CHECK(light.range == 12.0F);
    Light sun = aurore::world::default_light(LightType::Directional);
    sun.range = 5000.0F;
    settle_fields(sun);
    CHECK(sun.range == 5000.0F);
}

TEST_CASE("A spot has a place, a direction and a cone, and one that points nowhere is unusable",
          "[editor][lights]") {
    Scene scene;
    Light beam = aurore::world::default_light(LightType::Spot);
    beam.fog_strength = 2.5F;
    // A quarter turn about +Y turns -Z into -X.
    add_light(scene, beam,
              Transform{.position = {1.0F, 2.0F, 3.0F},
                        .rotation = glm::angleAxis(kHalfPi, glm::vec3(0.0F, 1.0F, 0.0F)),
                        .scale = {3.0F, 3.0F, 3.0F}});
    add_light(scene, aurore::world::default_light(LightType::Point));
    add_light(scene, aurore::world::default_light(LightType::Spot),
              Transform{.scale = {0.0F, 0.0F, 0.0F}});

    const LightFeed feed = feed_of(scene);

    CHECK(feed.spot == 1);
    CHECK(feed.point == 1);
    CHECK(feed.unusable == 1);
    REQUIRE(feed.lights.size() == 2);
    const auto& light = feed.lights[0];
    CHECK(light.type == static_cast<std::uint32_t>(aurore::lighting::LightType::Spot));
    CHECK(light.position_or_direction[2] == Approx(3.0F));
    CHECK(light.direction[0] == Approx(-1.0F));
    CHECK(light.direction[2] == Approx(0.0F).margin(1.0e-5F));
    CHECK(light.range == Approx(beam.range));
    CHECK(light.fog_strength == Approx(2.5F));
    const auto cone =
        aurore::lighting::spot_cone(beam.inner_angle_degrees, beam.outer_angle_degrees);
    CHECK(light.cone_scale == cone.scale);
    CHECK(light.cone_offset == cone.offset);
    CHECK(feed.lights[1].type == kPoint);
    CHECK(light_warning_text(LightSummary{.spot = 1}).empty());
}

TEST_CASE("The spots that cast shadows are fed by their entity, and one without a map is named",
          "[editor][lights]") {
    Scene scene;
    Light casting = aurore::world::default_light(LightType::Spot);
    casting.cast_shadows = true;
    Light plain = casting;
    plain.cast_shadows = false;
    Light point = aurore::world::default_light(LightType::Point);
    point.cast_shadows = true; // a point light has no shadow
    add_light(scene, plain);
    add_light(scene, point);
    const Entity lamp = add_light(scene, casting);
    const Entity unnamed = add_light(scene, casting);
    scene.registry().emplace<aurore::ecs::Name>(lamp, aurore::ecs::Name{.value = "Desk lamp"});

    const LightFeed feed = feed_of(scene);
    REQUIRE(feed.spot_shadows.size() == 2);
    CHECK(feed.spot_shadows[0].light == 2);
    CHECK(feed.spot_shadows[1].light == 3);

    const std::vector<std::uint64_t> keys{feed.spot_shadows[1].key, feed.spot_shadows[0].key};
    const std::vector<std::string> labels = light_labels(scene.registry(), keys);
    CHECK(labels ==
          std::vector<std::string>{aurore::editor::unnamed_entity_label(unnamed), "Desk lamp"});
    CHECK(light_warning_text(LightSummary{.without_shadow = {"Desk lamp", "Beam"}}) ==
          "no shadow from Desk lamp, Beam (at most 4 spots in view cast one)");

    // Another entity in the same place of the registry is another light.
    scene.registry().destroy(lamp);
    const Entity next = add_light(scene, casting);
    CHECK(next.index == lamp.index);
    CHECK(light_labels(scene.registry(), keys).size() == 1);
}

TEST_CASE("The status line says so when there is no light and counts the lights otherwise",
          "[editor][lights]") {
    CHECK(light_count_text(LightSummary{}) == "No lights in the scene");
    CHECK(light_count_text(LightSummary{.directional = 1, .point = 3}) ==
          "Lights: 1 directional, 3 point, 0 spot");
    CHECK(light_count_text(LightSummary{.spot = 2}) == "Lights: 0 directional, 0 point, 2 spot");
}

TEST_CASE("Ignored and skipped lights are named with their cause, and nothing when fine",
          "[editor][lights]") {
    CHECK(light_warning_text(LightSummary{.directional = 1, .point = 2}).empty());

    const std::string warning = light_warning_text(LightSummary{.directional = 3,
                                                                .point = 70,
                                                                .ignored_directional = 2,
                                                                .ignored_punctual = 7,
                                                                .unusable = 1});
    CHECK(warning.find("2 directional light(s) ignored") != std::string::npos);
    CHECK(warning.find("7 point or spot light(s) ignored") != std::string::npos);
    CHECK(warning.find(std::to_string(aurore::lighting::kMaxLights - 1U)) != std::string::npos);
    CHECK(warning.find("1 light(s) skipped") != std::string::npos);

    const std::string only_point = light_warning_text(LightSummary{.ignored_punctual = 1});
    CHECK(only_point.find("directional") == std::string::npos);
    CHECK(light_warning_text(LightSummary{.clusters_overflow = true}) ==
          "more than 32 lights overlap in part of the view, some are missing there");
}
