// 0053:T007 (ADR-0056 Decision 5): the crowns that leaves fall from, their record, and the passes
// of a frame with leaves, on the recording device. tests/test_gpu_leaves.cpp moves them on a real
// GPU.
#include <aurore/scene_renderer/leaf_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <glm/gtc/constants.hpp>
#include <limits>
#include <set>
#include <string_view>
#include <vector>

#include "counting_device.hpp"
#include "view_graph.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

VegetationDrawInput part(const core::Vec3& center, const core::Vec3& half_size, bool leaves) {
    VegetationDrawInput draw;
    draw.position_buffer = {.id = 101};
    draw.attribute_buffer = {.id = 102};
    draw.index_buffer = {.id = 103};
    draw.index_count = 6;
    draw.alpha_masked = leaves;
    draw.center = center;
    draw.radius = glm::length(half_size);
    draw.half_size = half_size;
    return draw;
}

// A tree with leaves, a bare one and a bush.
struct Plants {
    std::vector<VegetationTypeInput> types{{.first_draw = 0, .draw_count = 2, .tree = true},
                                           {.first_draw = 0, .draw_count = 1, .tree = true},
                                           {.first_draw = 1, .draw_count = 1}};
    std::vector<VegetationDrawInput> draws{part({0.0F, 5.0F, 0.0F}, {0.5F, 5.0F, 0.5F}, false),
                                           part({1.0F, 7.0F, 0.0F}, {2.0F, 3.0F, 4.0F}, true)};
    std::vector<VegetationInstance> instances{
        {.plant_type = 0, .position = {10.0F, 1.0F, 0.0F}, .scale = 1.0F}};

    [[nodiscard]] VegetationInput input() const {
        return {.types = types, .draws = draws, .instances = instances, .revision = 1};
    }
};

LeafCrown crown_at(float x, float half_width) {
    LeafCrown crown{};
    crown.center[0] = x;
    crown.half_width = half_width;
    crown.half_height = 1.0F;
    return crown;
}

} // namespace

TEST_CASE("a leaf's triangles use every vertex and are no slivers", "[scene_renderer][leaves]") {
    const auto indices = leaf_indices();
    CHECK(std::set(indices.begin(), indices.end()).size() == std::size_t{kLeafSections} * 3);
    for (std::size_t i = 0; i < indices.size(); i += 3) {
        const std::set<std::uint32_t> corners{indices.at(i), indices.at(i + 1), indices.at(i + 2)};
        CHECK(corners.size() == 3);
        CHECK(*corners.rbegin() - *corners.begin() <= 4);
    }
}

TEST_CASE("a crown fills the box of a tree's leaves", "[scene_renderer][leaves]") {
    Plants plants;
    SECTION("turned and scaled with the tree") {
        plants.instances[0].yaw = glm::half_pi<float>();
        plants.instances[0].scale = 2.0F;
        const std::vector<LeafCrown> crowns = tree_crowns(plants.input());
        REQUIRE(crowns.size() == 1);
        // The part is 1 m along x from the trunk, which the turn brings to -z.
        CHECK(crowns[0].center[0] == Approx(10.0F).margin(1.0e-4F));
        CHECK(crowns[0].center[1] == Approx(15.0F));
        CHECK(crowns[0].center[2] == Approx(-2.0F));
        CHECK(crowns[0].half_width == Approx(6.0F));
        CHECK(crowns[0].half_height == Approx(6.0F));
    }
    SECTION("a tree without such parts has one over its trunk") {
        plants.instances[0].plant_type = 1;
        const std::vector<LeafCrown> crowns = tree_crowns(plants.input());
        REQUIRE(crowns.size() == 1);
        CHECK(crowns[0].center[1] - crowns[0].half_height == Approx(5.0F));
        CHECK(crowns[0].center[1] + crowns[0].half_height == Approx(11.0F));
    }
    SECTION("a bush has none") {
        plants.instances[0].plant_type = 2;
        CHECK(tree_crowns(plants.input()).empty());
    }
}

TEST_CASE("the crowns of a frame are the nearest, in a fixed order", "[scene_renderer][leaves]") {
    const std::vector<LeafCrown> some{crown_at(100.0F, 1.0F), crown_at(21.0F, 2.0F),
                                      crown_at(-5.0F, 1.0F)};
    const std::vector<LeafCrown> near = crowns_near(some, core::Vec3{0.0F, 300.0F, 0.0F});
    REQUIRE(near.size() == 2); // the first is out of range, the second reaches into it
    CHECK(near[0].center[0] == 21.0F);
    CHECK(near[0].share == Approx(0.8F));
    CHECK(near[1].share == 1.0F);
    CHECK(leaves_on(near) == Approx(kLeavesPerSquareMetre * 5.0F * glm::pi<float>()));

    std::vector<LeafCrown> many;
    many.reserve(1000);
    for (int i = 0; i < 1000; ++i) {
        many.push_back(crown_at(static_cast<float>((i * 7) % 1000) * 0.02F, 1.0F));
    }
    const std::vector<LeafCrown> nearest = crowns_near(many, core::Vec3{0.0F});
    REQUIRE(nearest.size() == gpu_layouts::kMaxLeafCrowns);
    CHECK(nearest.back().share == Approx(1.0F));
    CHECK(std::ranges::is_sorted(nearest, {}, &LeafCrown::share));
    CHECK(std::ranges::max(nearest, {}, [](const LeafCrown& crown) {
              return crown.center[0];
          }).center[0] == Approx(255.0F * 0.02F));
}

TEST_CASE("no more leaves fall than the crowns have", "[scene_renderer][leaves]") {
    const std::vector<LeafCrown> small{crown_at(0.0F, 1.0F)};
    const std::vector<LeafCrown> large{crown_at(0.0F, 20.0F)};
    const auto params = [](float amount, std::span<const LeafCrown> near, double step = 0.01) {
        return make_leaf_params({.leaves = amount}, 1000, near, core::Vec3{0.0F}, 1.0, step, false);
    };
    CHECK(params(0.5F, large).in_use == 500.0F);
    CHECK(params(0.5F, large).births == 500);
    CHECK(params(1.0F, small).births == 79); // 25 on each of pi square metres
    CHECK(params(0.5F, small).births == 40);
    CHECK(params(1.0F, {}).births == 0);
    CHECK(params(1.0F, {}).crown_count == 0);
    CHECK(params(1.0F, small, -1.0).time_step == 0.0F);
    CHECK(params(1.0F, small, 9.0).time_step == static_cast<float>(kMaxParticleStep));
    CHECK(params(std::numeric_limits<float>::quiet_NaN(), small).in_use == 0.0F);
}

TEST_CASE("a character's velocity comes from its trail", "[scene_renderer][leaves]") {
    GrassTrail trail;
    CHECK(pusher_velocity(trail.pushers(0.0)) == glm::vec2{0.0F});
    double time = 0.0;
    float x = 0.0F;
    const auto walk = [&](float speed, int frames) {
        for (int i = 0; i < frames; ++i) {
            time += 1.0 / 60.0;
            x += speed / 60.0F;
            trail.record(x, 2.0F * x, 0.3F, time);
        }
        return pusher_velocity(trail.pushers(time));
    };
    CHECK(walk(3.0F, 1) == glm::vec2{0.0F}); // no way behind it yet
    const glm::vec2 walking = walk(3.0F, 60);
    CHECK(walking.x == Approx(3.0F).epsilon(0.01));
    CHECK(walking.y == Approx(6.0F).epsilon(0.01));
    CHECK(walk(0.0F, 30) == glm::vec2{0.0F});
    x += 50.0F; // put somewhere else
    CHECK(walk(0.0F, 1) == glm::vec2{0.0F});

    walk(3.0F, 60);
    const std::vector<GrassPusher> pushers = trail.pushers(time);
    const LeafParams params =
        make_leaf_params({.leaves = 1.0F, .pushers = pushers, .feet_height = 7.0F}, 100, {},
                         core::Vec3{0.0F}, 0.0, 0.0, false);
    CHECK(params.feet[0] == x);
    CHECK(params.feet[1] == 7.0F);
    CHECK(params.feet[2] == 2.0F * x);
    CHECK(params.feet_radius == 0.3F);
    CHECK(params.feet_velocity[1] == Approx(6.0F).epsilon(0.01));
    CHECK(make_leaf_params({.leaves = 1.0F}, 100, {}, core::Vec3{0.0F}, 0.0, 0.0, false)
              .feet_radius == 0.0F);
}

TEST_CASE("the leaves start anew with the scene and after a jump of the camera, not after an edit",
          "[scene_renderer][leaves]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    SceneRenderer renderer(device, desc);
    const Plants plants;
    VegetationInput vegetation = plants.input();
    ParticleInput particles{.leaves = 0.1F};
    FrameInput input;
    input.camera.aspect = 1.0F;
    input.render_width = 64;
    input.render_height = 64;
    input.vegetation = &vegetation;
    input.particles = &particles;
    const auto spread = [&] {
        test::ViewGraph graph(device);
        renderer.begin_frame(input);
        REQUIRE(device.render_frame(
            [&](rhi::CommandList& cmd) { graph.record(renderer, cmd, ViewDesc{}); }));
        REQUIRE(renderer.frame_stats().leaves > 0);
        return renderer.frame_stats().leaves_spread;
    };
    CHECK(spread());
    CHECK_FALSE(spread());

    // Play and Stop show a copy of the scene, with the same plants.
    particles.leaves = 0.6F;
    particles.restart = true;
    CHECK(spread());
    particles.restart = false;
    CHECK_FALSE(spread());

    input.camera.position.x += 2.0F * kLeafCameraJump;
    CHECK(spread());

    // Another weather, and a plant more.
    particles.leaves = 1.0F;
    input.reset_fog_history = true;
    vegetation.revision = 2;
    CHECK_FALSE(spread());
}

TEST_CASE("a frame has the passes of the leaves only where some can fall",
          "[scene_renderer][leaves]") {
    test::CountingDevice device;
    device.enable_frames(true);
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    SceneRenderer renderer(device, desc);
    Plants plants;
    VegetationInput vegetation = plants.input();
    ParticleInput particles{.leaves = 0.5F};
    FrameInput input;
    input.camera.aspect = 1.0F;
    input.render_width = 64;
    input.render_height = 64;
    input.vegetation = &vegetation;
    input.particles = &particles;
    const auto run = [&](const ViewDesc& view = {}) {
        test::ViewGraph graph(device);
        renderer.begin_frame(input);
        REQUIRE(
            device.render_frame([&](rhi::CommandList& cmd) { graph.record(renderer, cmd, view); }));
    };
    const auto passes = [&](std::string_view name) {
        return std::ranges::count(device.last_frame().timings, name, &rhi::GpuPassTiming::name);
    };

    run();
    CHECK(renderer.frame_stats().leaves ==
          quality_profile(QualityLevel::High).particles.leaf_slots / 2);
    CHECK(passes("Ground map") == 1);
    CHECK(passes("Leaf simulation") == 1);
    CHECK(passes("Leaves") == 1);
    run();
    CHECK(passes("Ground map") == 0); // it is kept
    CHECK(passes("Leaf simulation") == 1);
    CHECK(passes("Leaves") == 1);

    SECTION("not without an amount") {
        particles = {.rain = 0.5F};
    }
    SECTION("not without a tree") {
        plants.instances[0].plant_type = 2;
        vegetation.revision = 2;
    }
    SECTION("not without vegetation") {
        input.vegetation = nullptr;
    }
    run();
    CHECK(renderer.frame_stats().leaves == 0);
    CHECK(passes("Leaf simulation") == 0);
    CHECK(passes("Leaves") == 0);
}
