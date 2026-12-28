// 0025:T004 (ADR-0058 Decision 6): which spots have a shadow map, what a map shows, and that a lit
// surface stays out of its own shadow for any cone.

#include <aurore/core/camera.hpp>
#include <aurore/core/math.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/spot_shadow_logic.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/vec4.hpp>
#include <limits>
#include <random>
#include <vector>

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

lighting::LightData spot(core::Vec3 position, core::Vec3 direction, float outer_degrees,
                         float range = 20.0F) {
    lighting::LightData light;
    light.type = static_cast<std::uint32_t>(lighting::LightType::Spot);
    const core::Vec3 axis = glm::normalize(direction);
    for (int i = 0; i < 3; ++i) {
        light.position_or_direction[i] = position[i];
        light.direction[i] = axis[i];
        light.color[i] = 1.0F;
    }
    light.range = range;
    light.intensity = 5.0F;
    const lighting::SpotCone cone = lighting::spot_cone(0.5F * outer_degrees, outer_degrees);
    light.cone_scale = cone.scale;
    light.cone_offset = cone.offset;
    return light;
}

// A unit vector at a right angle to `axis`.
core::Vec3 beside(core::Vec3 axis) {
    return glm::normalize(glm::cross(axis, std::abs(axis.x) < 0.9F ? core::Vec3{1.0F, 0.0F, 0.0F}
                                                                   : core::Vec3{0.0F, 1.0F, 0.0F}));
}

std::vector<std::uint64_t> holders(const SpotShadowSlots& slots) {
    std::vector<std::uint64_t> keys;
    for (const auto& slot : slots) {
        if (slot.has_value()) {
            keys.push_back(*slot);
        }
    }
    std::ranges::sort(keys);
    return keys;
}

} // namespace

TEST_CASE("the nearest spots have the shadow maps, and the others are named nearest first",
          "[scene_renderer][shadows]") {
    const std::vector<SpotShadowCandidate> candidates{
        {.key = 1, .distance = 9.0F},  {.key = 2, .distance = 3.0F}, {.key = 3, .distance = 30.0F},
        {.key = 4, .distance = 12.0F}, {.key = 5, .distance = 1.0F}, {.key = 6, .distance = 5.0F}};
    const SpotShadowChoice choice = choose_spot_shadows(candidates, {});
    CHECK(holders(choice.slots) == std::vector<std::uint64_t>{1, 2, 5, 6});
    CHECK(choice.without == std::vector<std::uint64_t>{4, 3});

    const SpotShadowChoice few = choose_spot_shadows(std::span(candidates).first(2), {});
    CHECK(holders(few.slots) == std::vector<std::uint64_t>{1, 2});
    CHECK(few.without.empty());
    CHECK(holders(choose_spot_shadows({}, few.slots).slots).empty());
}

TEST_CASE("a spot keeps its shadow map, in its layer, until another is clearly nearer",
          "[scene_renderer][shadows]") {
    // Key 4 has the last map; key 5 passes it back and forth.
    const auto at = [](float fourth, float fifth) {
        return std::vector<SpotShadowCandidate>{{.key = 1, .distance = 1.0F},
                                                {.key = 2, .distance = 1.0F},
                                                {.key = 3, .distance = 1.0F},
                                                {.key = 4, .distance = fourth},
                                                {.key = 5, .distance = fifth}};
    };
    const SpotShadowSlots first = choose_spot_shadows(at(10.0F, 11.0F), {}).slots;
    CHECK(holders(first) == std::vector<std::uint64_t>{1, 2, 3, 4});
    SpotShadowSlots held = first;
    for (int frame = 0; frame < 20; ++frame) {
        held = choose_spot_shadows(at(10.0F, frame % 2 == 0 ? 9.0F : 11.0F), held).slots;
        CHECK(held == first);
    }

    // Clearly nearer: it takes the layer of the one it replaces, and keeps it in turn.
    held = choose_spot_shadows(at(10.0F, 7.0F), held).slots;
    CHECK(holders(held) == std::vector<std::uint64_t>{1, 2, 3, 5});
    for (std::size_t slot = 0; slot < held.size(); ++slot) {
        CHECK((held[slot] == first[slot] || first[slot] == 4U));
    }
    CHECK(choose_spot_shadows(at(8.0F, 9.0F), held).slots == held);
}

TEST_CASE("only a spot that gives light and has a cone casts a shadow",
          "[scene_renderer][shadows]") {
    const lighting::LightData usable = spot({0.0F, 5.0F, 0.0F}, {0.0F, -1.0F, 0.0F}, 60.0F);
    CHECK(casts_spot_shadow(usable));
    const auto changed = [&usable](auto change) {
        lighting::LightData light = usable;
        change(light);
        return casts_spot_shadow(light);
    };
    CHECK_FALSE(changed([](lighting::LightData& light) {
        light.type = static_cast<std::uint32_t>(lighting::LightType::Point);
    }));
    CHECK_FALSE(changed([](lighting::LightData& light) { light.intensity = 0.0F; }));
    CHECK_FALSE(changed([](lighting::LightData& light) { light.range = 0.0F; }));
    CHECK_FALSE(changed([](lighting::LightData& light) { light.cone_scale = 0.0F; }));
    CHECK_FALSE(changed([](lighting::LightData& light) {
        light.position_or_direction[1] = std::numeric_limits<float>::quiet_NaN();
    }));
}

TEST_CASE("a spot counts as in view when the camera may see what it lights",
          "[scene_renderer][shadows]") {
    const core::Camera camera{}; // at z = 3, looking down -z
    const auto seen = [&camera](const lighting::LightData& light) {
        return spot_in_view(light, camera.view_projection());
    };
    const core::Vec3 behind{0.0F, 0.0F, 13.0F};
    CHECK(seen(spot({0.0F, 0.0F, -5.0F}, {0.0F, -1.0F, 0.0F}, 40.0F)));
    CHECK(seen(spot(behind, {0.0F, 0.0F, -1.0F}, 40.0F))); // over the camera's shoulder
    CHECK_FALSE(seen(spot(behind, {0.0F, 0.0F, 1.0F}, 40.0F)));
    CHECK_FALSE(seen(spot(behind, {0.0F, 0.0F, -1.0F}, 40.0F, 5.0F))); // it ends before it
    CHECK_FALSE(seen(spot({60.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, 40.0F)));
}

TEST_CASE("the map of a spot shows its whole cone, from close to the light to its range",
          "[scene_renderer][shadows]") {
    for (const float outer : {1.0F, 10.0F, 45.0F, 90.0F, 150.0F, 170.0F}) {
        for (const core::Vec3 axis :
             {core::Vec3{0.0F, -1.0F, 0.0F}, core::Vec3{0.0F, 1.0F, 0.0F},
              core::Vec3{1.0F, -2.0F, 0.5F}, core::Vec3{0.0F, 0.0F, -1.0F}}) {
            CAPTURE(outer, axis.x, axis.y, axis.z);
            const lighting::LightData light = spot({3.0F, 4.0F, 5.0F}, axis, outer);
            const SpotShadowData shadow = make_spot_shadow(light, 1024);
            const core::Mat4 matrix = glm::make_mat4(shadow.view_projection);
            const core::Vec3 apex{3.0F, 4.0F, 5.0F};
            const core::Vec3 along = glm::normalize(axis);
            const core::Vec3 u = beside(along);
            const core::Vec3 v = glm::cross(along, u);
            const float half = glm::radians(0.5F * outer);
            float widest = 0.0F;
            for (int step = 0; step < 16; ++step) {
                const float turn = glm::radians(22.5F * static_cast<float>(step));
                const core::Vec3 out = (u * std::cos(turn)) + (v * std::sin(turn));
                const core::Vec3 edge = (along * std::cos(half)) + (out * std::sin(half));
                const glm::vec4 clip = matrix * glm::vec4(apex + (edge * light.range), 1.0F);
                REQUIRE(clip.w > 0.0F);
                widest = std::max({widest, std::abs(clip.x / clip.w), std::abs(clip.y / clip.w)});
            }
            // The filter's texels fit between the cone and the map's edge.
            CHECK(widest < 1.0F - (2.0F * 1.5F / 1024.0F));
            CHECK(widest > 0.9F);
            const auto depth = [&](float distance) {
                const glm::vec4 clip = matrix * glm::vec4(apex + (along * distance), 1.0F);
                return clip.z / clip.w;
            };
            CHECK(depth(0.06F) > 0.0F);
            CHECK(depth(1.0F) < depth(2.0F));
            CHECK(depth(light.range) < 1.0F);
        }
    }
}

TEST_CASE("no cone and no slope puts a lit surface in its own shadow",
          "[scene_renderer][shadows]") {
    std::mt19937 random(25);
    std::uniform_real_distribution<float> unit(0.0F, 1.0F);
    int compared = 0;
    for (const float outer : {1.0F, 10.0F, 45.0F, 90.0F, 120.0F, 150.0F, 170.0F}) {
        const lighting::LightData light = spot({0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, -1.0F}, outer);
        const SpotShadowData shadow = make_spot_shadow(light, 1024);
        const float side = std::tan(glm::radians(0.5F * outer));
        for (int sample = 0; sample < 400; ++sample) {
            // The light looks down -z: a place is its slope sideways times its depth.
            const float turn = 6.2831853F * unit(random);
            const float way = side * std::sqrt(unit(random));
            const core::Vec3 ray{way * std::cos(turn), way * std::sin(turn), -1.0F};
            const float depth = 0.2F + (unit(random) * 15.0F);
            const core::Vec3 place = ray * depth;
            const core::Vec3 normal = glm::normalize(
                core::Vec3{unit(random) - 0.5F, unit(random) - 0.5F, unit(random) - 0.5F});
            if (glm::dot(normal, -glm::normalize(ray)) < 0.02F) {
                continue; // its light is as good as nothing
            }
            const core::Vec3 moved =
                place + (normal * spot_shadow_offset(shadow, depth, -normal.z));
            if (moved.z > -0.01F) {
                continue; // past the light
            }
            const core::Vec3 centre = moved / -moved.z;
            for (int y = -2; y <= 2; ++y) {
                for (int x = -2; x <= 2; ++x) {
                    const core::Vec3 texel = centre + (core::Vec3{x, y, 0} * shadow.texel_size);
                    const float facing = glm::dot(normal, texel);
                    if (facing >= 0.0F) {
                        continue; // the map does not see the plane there
                    }
                    const float drawn = glm::dot(normal, place) / facing; // the depth in the map
                    CAPTURE(outer, depth, normal.x, normal.y, normal.z, x, y);
                    REQUIRE(-moved.z <= drawn * (1.0F + 1.0e-6F));
                    ++compared;
                }
            }
        }
    }
    CHECK(compared > 10000);
}

TEST_CASE("the shadow of a spot starts close to the foot of what casts it",
          "[scene_renderer][shadows]") {
    // The ground 5 m under a light that shines at 45 degrees: a caster lower than the offset is
    // lost, so it stays below the height of a shoe for the cones in use.
    const auto height = [](float outer) {
        const lighting::LightData light = spot({0.0F, 5.0F, 0.0F}, {1.0F, -1.0F, 0.0F}, outer);
        const float along = 5.0F * std::sqrt(2.0F);
        return spot_shadow_offset(make_spot_shadow(light, kSpotShadowMapSize), along,
                                  -std::sqrt(0.5F));
    };
    CHECK(height(10.0F) < 0.005F);
    CHECK(height(45.0F) < 0.02F);
    CHECK(height(90.0F) < 0.04F);
    CHECK(height(150.0F) < 0.15F);
}

TEST_CASE("cull_draws keeps for each spot the casters inside its map",
          "[scene_renderer][culling][shadows]") {
    const core::Camera camera{}; // at z = 3, looking down -z
    const auto box_at = [](core::Vec3 position) {
        Draw draw{};
        draw.model = glm::translate(core::Mat4{1.0F}, position);
        draw.bounds = {.min = core::Vec3{-0.5F}, .max = core::Vec3{0.5F}, .valid = true};
        return draw;
    };
    std::vector<Draw> draws{box_at({0.0F, 0.0F, 0.0F}), box_at({0.0F, 0.0F, 20.0F}),
                            box_at({0.0F, 6.0F, 20.0F}), box_at({0.0F, 0.0F, 0.0F})};
    draws.back().casts_shadow = false;
    SpotViews spots;
    // Behind the camera, over the second box and under the third.
    spots[2] =
        glm::make_mat4(make_spot_shadow(spot({0.0F, 4.0F, 20.0F}, {0.0F, -1.0F, 0.0F}, 60.0F), 1024)
                           .view_projection);
    const DrawCulling culling = cull_draws(draws, camera, {}, spots);
    CHECK(culling.views == std::vector<std::uint32_t>{kCameraView, cascade_view(kFirstSpotView + 2),
                                                      0U, kCameraView});
    CHECK(culling.shadow_drawn == 1);
    CHECK(culling.shadow_culled == 2);
}
