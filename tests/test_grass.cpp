// 0038:T003b (ADR-0037 sections 1, 5 and 6): the procedural ground grass's CPU side - the input
// validation, the candidate grid, the terrain sampling, the blade placement, density, thinning and
// culling maths that shaders/grass_generate.comp.slang mirrors, the character's push and trail
// that shaders/grass.vert.slang uses, the grass buffer and record - and the scene renderer's grass
// generation pass and indirect draw on the fakes.

#include <aurore/core/camera.hpp>
#include <aurore/ecs/terrain.hpp>
#include <aurore/lighting/light_data.hpp>
#include <aurore/rhi/command_list.hpp>
#include <aurore/scene/terrain.hpp>
#include <aurore/scene_renderer/grass_logic.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

#include "counting_device.hpp"

using namespace aurore;
using namespace aurore::scene_renderer;
using Catch::Approx;

namespace {

// A square terrain of `n` samples, `spacing` m apart, centred on `translation`, with a gentle
// pseudo-random relief and grass (layer 1) on its x < 0 half, rock (layer 2) on the other.
struct TestTerrain {
    std::uint32_t n = 65;
    float spacing = 1.0F;
    float height_scale = 20.0F;
    core::Vec3 translation{0.0F, -2.0F, 0.0F};
    std::vector<std::uint16_t> heights;
    std::vector<std::uint8_t> weights;

    explicit TestTerrain(bool relief = true) {
        heights.resize(std::size_t{n} * n);
        weights.resize(std::size_t{n} * n * 4, 0);
        for (std::uint32_t z = 0; z < n; ++z) {
            for (std::uint32_t x = 0; x < n; ++x) {
                const std::size_t i = (std::size_t{z} * n) + x;
                heights[i] =
                    relief ? static_cast<std::uint16_t>(20000 + ((x * 977U + z * 613U) % 3000U))
                           : std::uint16_t{0};
                const bool grass_half = x < (n - 1) / 2;
                weights[(i * 4) + (grass_half ? 1 : 2)] = 255;
            }
        }
    }

    [[nodiscard]] ecs::Terrain ecs_terrain() const {
        ecs::Terrain terrain;
        terrain.sample_count = n;
        terrain.spacing = spacing;
        terrain.height_scale = height_scale;
        terrain.heights = heights;
        terrain.weights = weights;
        return terrain;
    }
};

GrassInput grass_of(const TestTerrain& terrain) {
    GrassInput input;
    input.heights = terrain.heights;
    input.weights = terrain.weights;
    input.sample_count = terrain.n;
    input.spacing = terrain.spacing;
    input.height_scale = terrain.height_scale;
    input.translation = terrain.translation;
    input.terrain_revision = 1;
    input.layer_density = {0.0F, 40.0F, 0.0F, 0.0F};
    input.draw_distance = 60.0F;
    input.material_index = 3;
    input.bindless_texture_index = 0;
    return input;
}

core::Camera camera_at(core::Vec3 position, core::Vec3 target) {
    core::Camera camera;
    camera.position = position;
    camera.target = target;
    camera.aspect = 1.0F;
    camera.near_plane = 0.1F;
    camera.far_plane = 500.0F;
    return camera;
}

// The record as the renderer fills it for a camera (only the fields the grass reads).
VegetationParams params_for(const GrassInput& input, const core::Camera& camera,
                            float shadow_margin = 0.0F) {
    VegetationParams params{};
    const core::Mat4 view_projection = camera.view_projection();
    std::memcpy(params.view_projection[0], &view_projection, sizeof(params.view_projection[0]));
    params.camera_position[0] = camera.position.x;
    params.camera_position[1] = camera.position.y;
    params.camera_position[2] = camera.position.z;
    const GrassBufferLayout layout = build_grass_buffer(input);
    fill_grass_params(params, input, layout, camera.position, shadow_margin);
    return params;
}

} // namespace

TEST_CASE("a grass input that cannot be drawn names why", "[scene_renderer][grass]") {
    const TestTerrain terrain;
    const GrassInput valid = grass_of(terrain);
    CHECK(grass_input_error(valid).empty());

    const auto broken = [&](auto&& change) {
        GrassInput input = valid;
        change(input);
        return grass_input_error(input);
    };
    CHECK_FALSE(broken([](GrassInput& g) { g.sample_count = 1; }).empty());
    CHECK_FALSE(broken([](GrassInput& g) { g.heights = g.heights.first(10); }).empty());
    CHECK_FALSE(broken([](GrassInput& g) { g.weights = g.weights.first(12); }).empty());
    CHECK(broken([](GrassInput& g) { g.weights = {}; }).empty()); // no weights: layer 0 alone
    CHECK_FALSE(broken([](GrassInput& g) { g.spacing = 0.0F; }).empty());
    CHECK_FALSE(broken([](GrassInput& g) { g.height_scale = NAN; }).empty());
    CHECK_FALSE(broken([](GrassInput& g) { g.translation.x = INFINITY; }).empty());
    CHECK_FALSE(broken([](GrassInput& g) { g.layer_density[1] = -1.0F; }).empty());
    CHECK_FALSE(broken([](GrassInput& g) { g.layer_density[1] = 401.0F; }).empty());
    CHECK_FALSE(broken([](GrassInput& g) { g.layer_density = {0.0F, 0.0F, 0.0F, 0.0F}; }).empty());
    CHECK_FALSE(broken([](GrassInput& g) { g.height_min = 0.0F; }).empty());
    CHECK_FALSE(broken([](GrassInput& g) { g.width_max = g.width_min * 0.5F; }).empty());
    CHECK_FALSE(broken([](GrassInput& g) { g.draw_distance = 0.0F; }).empty());
    CHECK_FALSE(broken([](GrassInput& g) { g.bindless_texture_index = kNoTexture; }).empty());
    const std::vector<GrassPusher> too_many(kMaxGrassPushers + 1);
    CHECK_FALSE(broken([&](GrassInput& g) { g.pushers = too_many; }).empty());
}

TEST_CASE("the grass cell holds one blade at the largest density and grows to bound the grid",
          "[scene_renderer][grass]") {
    const TestTerrain terrain;
    GrassInput input = grass_of(terrain);
    CHECK(grass_cell_size(input) == Approx(1.0F / std::sqrt(40.0F)));
    input.layer_density = {10.0F, 25.0F, 0.0F, 0.0F};
    CHECK(grass_cell_size(input) == Approx(0.2F));
    // 400 blades per m² to 500 m would need 20000 cells per side.
    input.layer_density = {0.0F, 400.0F, 0.0F, 0.0F};
    input.draw_distance = 500.0F;
    CHECK(grass_cell_size(input) == Approx(1000.0F / kMaxGrassGridSide));
}

TEST_CASE("the grass grid covers the camera's draw-distance square within the terrain",
          "[scene_renderer][grass]") {
    const TestTerrain terrain; // 64 m wide, centred on the origin
    GrassInput input = grass_of(terrain);
    input.draw_distance = 10.0F;
    const float cell = 0.5F;
    const GrassGrid inside = grass_grid(input, cell, {0.0F, 5.0F, 0.0F});
    CHECK(inside.origin_x == -20);
    CHECK(inside.origin_z == -20);
    CHECK(inside.count_x == 41);
    CHECK(inside.count_z == 41);
    // Near the +x edge the square is clipped at x = 32 m.
    const GrassGrid edge = grass_grid(input, cell, {30.0F, 5.0F, 0.0F});
    CHECK(edge.origin_x == 40);
    CHECK(edge.count_x == 25);
    CHECK(edge.count_z == 41);
    // Far outside: nothing.
    const GrassGrid outside = grass_grid(input, cell, {100.0F, 5.0F, 0.0F});
    CHECK(outside.count_x == 0);
    CHECK(outside.count_z == 0);
    CHECK(grass_grid(input, cell, {NAN, 0.0F, 0.0F}).count_x == 0);
}

TEST_CASE("the grass reads the terrain as scene::terrain_surface_at does",
          "[scene_renderer][grass]") {
    const TestTerrain terrain;
    const ecs::Terrain reference = terrain.ecs_terrain();
    const GrassInput input = grass_of(terrain);
    const VegetationParams params =
        params_for(input, camera_at({0.0F, 30.0F, 0.0F}, {0.0F, 0.0F, -1.0F}));
    for (const auto [x, z] : {std::pair{0.3F, 0.7F}, std::pair{-12.25F, 5.9F},
                              std::pair{31.9F, -31.9F}, std::pair{7.5F, 7.25F}}) {
        CAPTURE(x, z);
        const std::optional<GrassGround> ground =
            grass_ground(params, terrain.heights, terrain.weights, x, z);
        const std::optional<scene::TerrainSurfacePoint> expected = scene::terrain_surface_at(
            reference, x - terrain.translation.x, z - terrain.translation.z);
        REQUIRE(ground.has_value());
        REQUIRE(expected.has_value());
        CHECK(ground->height == Approx(expected->height + terrain.translation.y).margin(1.0e-4));
        for (std::size_t layer = 0; layer < 4; ++layer) {
            CHECK(ground->weights.at(layer) == Approx(expected->weights.at(layer)).margin(1.0e-5));
        }
        const float slope = std::acos(ground->normal.y) * 180.0F / std::numbers::pi_v<float>;
        CHECK(slope == Approx(expected->slope_degrees).margin(1.0e-2));
    }
    CHECK_FALSE(grass_ground(params, terrain.heights, terrain.weights, 33.0F, 0.0F).has_value());
    // No weights: the terrain's first layer alone.
    const std::optional<GrassGround> plain = grass_ground(params, terrain.heights, {}, 1.0F, 1.0F);
    REQUIRE(plain.has_value());
    CHECK(plain->weights == std::array<float, 4>{1.0F, 0.0F, 0.0F, 0.0F});
}

TEST_CASE("the grass thins from a quarter of its draw distance to none at it",
          "[scene_renderer][grass]") {
    CHECK(grass_thinning(0.0F, 60.0F) == 1.0F);
    CHECK(grass_thinning(15.0F, 60.0F) == 1.0F);
    CHECK(grass_thinning(37.5F, 60.0F) == Approx(0.5F));
    CHECK(grass_thinning(60.0F, 60.0F) == 0.0F);
    CHECK(grass_thinning(90.0F, 60.0F) == 0.0F);
    CHECK(grass_thinning(1.0F, 0.0F) == 0.0F);
    CHECK(grass_thinning(NAN, 60.0F) == 0.0F);
}

TEST_CASE("the blades grow at the layers' densities and only where they grow",
          "[scene_renderer][grass]") {
    const TestTerrain terrain;
    const GrassInput input = grass_of(terrain);
    const VegetationParams params =
        params_for(input, camera_at({0.0F, 30.0F, 0.0F}, {0.0F, 0.0F, -1.0F}));
    const float cell = params.grass_view[1];
    // The 10 m square on each side of x = 0, within the full-density radius (15 m).
    std::size_t grass_side = 0;
    std::size_t rock_side = 0;
    const auto first = static_cast<std::int32_t>(std::floor(-10.0F / cell));
    const auto last = static_cast<std::int32_t>(std::ceil(10.0F / cell));
    for (std::int32_t cz = first; cz <= last; ++cz) {
        for (std::int32_t cx = first; cx <= last; ++cx) {
            const std::optional<GrassBlade> blade =
                grass_blade(params, terrain.heights, terrain.weights, cx, cz, false);
            if (!blade.has_value()) {
                continue;
            }
            const float x = blade->position[0];
            const float z = blade->position[2];
            if (std::abs(z) > 10.0F || std::abs(x) > 10.0F) {
                continue;
            }
            // The weights blend over the one cell around x = 0.
            if (x < -1.0F) {
                ++grass_side;
            } else if (x > 1.0F) {
                ++rock_side;
            }
        }
    }
    const double expected = 40.0 * 9.0 * 20.0; // blades per m² x the pure grass area
    CHECK(static_cast<double>(grass_side) == Approx(expected).epsilon(0.08));
    CHECK(rock_side == 0);
}

TEST_CASE("a blade is a stable function of its cell, within the settings' ranges",
          "[scene_renderer][grass]") {
    const TestTerrain terrain;
    GrassInput input = grass_of(terrain);
    input.layer_density = {40.0F, 40.0F, 40.0F, 40.0F};
    input.height_min = 0.3F;
    input.height_max = 0.5F;
    input.width_min = 0.02F;
    input.width_max = 0.04F;
    const VegetationParams near =
        params_for(input, camera_at({0.0F, 30.0F, 0.0F}, {0.0F, 0.0F, -1.0F}));
    // A camera that moves (within the full-density radius) does not change a blade.
    const VegetationParams moved =
        params_for(input, camera_at({2.0F, 31.0F, 1.0F}, {0.0F, 0.0F, -1.0F}));
    std::size_t blades = 0;
    for (std::int32_t cz = -20; cz <= 20; ++cz) {
        for (std::int32_t cx = -20; cx <= 20; ++cx) {
            const std::optional<GrassBlade> a =
                grass_blade(near, terrain.heights, terrain.weights, cx, cz, false);
            const std::optional<GrassBlade> b =
                grass_blade(moved, terrain.heights, terrain.weights, cx, cz, false);
            REQUIRE(a.has_value() == b.has_value());
            if (!a.has_value()) {
                continue;
            }
            ++blades;
            CHECK(a->position[0] == b->position[0]);
            CHECK(a->position[1] == b->position[1]);
            CHECK(a->position[2] == b->position[2]);
            CHECK(a->height == b->height);
            CHECK(a->width == b->width);
            CHECK(a->yaw == b->yaw);
            CHECK(a->normal == b->normal);
            CHECK(a->variation == b->variation);
            const float cell = near.grass_view[1];
            CHECK(a->position[0] >= static_cast<float>(cx) * cell);
            CHECK(a->position[0] < static_cast<float>(cx + 1) * cell);
            CHECK(a->height >= 0.3F);
            CHECK(a->height <= 0.5F);
            CHECK(a->width >= 0.02F);
            CHECK(a->width <= 0.04F);
            CHECK(a->yaw >= 0.0F);
            CHECK(a->yaw < 2.0F * std::numbers::pi_v<float>);
            const std::optional<GrassGround> ground = grass_ground(
                near, terrain.heights, terrain.weights, a->position[0], a->position[2]);
            REQUIRE(ground.has_value());
            CHECK(a->position[1] == ground->height);
        }
    }
    // At the largest density in every layer, every cell has its blade.
    CHECK(blades == 41U * 41U);
}

TEST_CASE("distant blades thin out and shrink, and none grow past the draw distance",
          "[scene_renderer][grass]") {
    TestTerrain terrain;
    terrain.n = 257; // 256 m wide
    terrain.heights.assign(std::size_t{terrain.n} * terrain.n, 0);
    terrain.weights.assign(std::size_t{terrain.n} * terrain.n * 4, 0);
    for (std::size_t i = 0; i < std::size_t{terrain.n} * terrain.n; ++i) {
        terrain.weights[(i * 4) + 1] = 255;
    }
    GrassInput input = grass_of(terrain);
    input.draw_distance = 40.0F;
    input.layer_density = {0.0F, 4.0F, 0.0F, 0.0F};
    const VegetationParams params =
        params_for(input, camera_at({0.0F, 30.0F, 0.0F}, {0.0F, 0.0F, -1.0F}));
    const float cell = params.grass_view[1];
    std::array<std::size_t, 5> per_ring{}; // 10 m rings
    float far_height = 0.0F;
    const auto reach = static_cast<std::int32_t>(std::ceil(50.0F / cell));
    for (std::int32_t cz = -reach; cz <= reach; ++cz) {
        for (std::int32_t cx = -reach; cx <= reach; ++cx) {
            const std::optional<GrassBlade> blade =
                grass_blade(params, terrain.heights, terrain.weights, cx, cz, false);
            if (!blade.has_value()) {
                continue;
            }
            const float distance = std::hypot(blade->position[0], blade->position[2]);
            REQUIRE(distance < 40.0F);
            ++per_ring.at(static_cast<std::size_t>(distance / 10.0F));
            if (distance > 38.0F) {
                far_height = std::max(far_height, blade->height);
            }
        }
    }
    // Ring areas grow (pi (r2^2 - r1^2)); the density per ring falls past 10 m.
    const auto density = [&](std::size_t ring) {
        const double r1 = 10.0 * static_cast<double>(ring);
        const double r2 = r1 + 10.0;
        return static_cast<double>(per_ring.at(ring)) /
               (std::numbers::pi * ((r2 * r2) - (r1 * r1)));
    };
    CHECK(density(0) == Approx(4.0).epsilon(0.1));
    CHECK(density(1) < density(0));
    CHECK(density(2) < density(1));
    CHECK(density(3) < density(2));
    CHECK(per_ring.at(4) == 0);
    // The last blades are shrunk well below the shortest full blade.
    CHECK(far_height < input.height_min);
}

TEST_CASE("blades outside the main view are culled", "[scene_renderer][grass]") {
    const TestTerrain terrain;
    GrassInput input = grass_of(terrain);
    input.layer_density = {40.0F, 40.0F, 40.0F, 40.0F};
    // Looking down -z from above the terrain: the blades behind (z > 2) are culled.
    const VegetationParams params =
        params_for(input, camera_at({0.0F, 2.0F, 0.0F}, {0.0F, 1.0F, -10.0F}));
    std::size_t behind = 0;
    std::size_t ahead = 0;
    for (std::int32_t cz = -40; cz <= 40; ++cz) {
        for (std::int32_t cx = -10; cx <= 10; ++cx) {
            const std::optional<GrassBlade> kept =
                grass_blade(params, terrain.heights, terrain.weights, cx, cz, true);
            const std::optional<GrassBlade> all =
                grass_blade(params, terrain.heights, terrain.weights, cx, cz, false);
            REQUIRE(all.has_value());
            if (all->position[2] > 2.0F) {
                behind += kept.has_value() ? 1 : 0;
            } else if (all->position[2] < -3.0F) {
                ahead += kept.has_value() ? 1 : 0;
            }
        }
    }
    CHECK(behind == 0);
    CHECK(ahead > 0);

    // 0038:T005b: the shadow margin keeps the blades just behind the camera, whose shadows can
    // fall into the view, and still culls those beyond it.
    const VegetationParams shadowed =
        params_for(input, camera_at({0.0F, 2.0F, 0.0F}, {0.0F, 1.0F, -10.0F}), 3.0F);
    CHECK(shadowed.grass_shadow_margin == 3.0F);
    std::size_t near_behind = 0;
    std::size_t far_behind = 0;
    for (std::int32_t cz = -40; cz <= 40; ++cz) {
        for (std::int32_t cx = -10; cx <= 10; ++cx) {
            const std::optional<GrassBlade> kept =
                grass_blade(shadowed, terrain.heights, terrain.weights, cx, cz, true);
            if (!kept.has_value()) {
                continue;
            }
            if (kept->position[2] > 0.5F && kept->position[2] < 2.0F &&
                std::abs(kept->position[0]) < 1.0F) {
                ++near_behind;
            } else if (kept->position[2] > 5.0F) {
                ++far_behind;
            }
        }
    }
    CHECK(near_behind > 0);
    CHECK(far_behind == 0);
}

TEST_CASE("a blade curls forward with its lean and tapers to its tip", "[scene_renderer][grass]") {
    GrassBlade blade{};
    blade.position[0] = 1.0F;
    blade.position[1] = 2.0F;
    blade.position[2] = 3.0F;
    blade.height = 0.5F;
    blade.width = 0.04F;
    blade.yaw = 0.0F;      // faces +x, spans z
    blade.variation = 255; // full lean
    const core::Vec3 root_left = grass_blade_vertex(blade, 0.0F, -1.0F);
    CHECK(root_left.x == Approx(1.0F));
    CHECK(root_left.y == Approx(2.0F));
    CHECK(root_left.z == Approx(3.0F - 0.02F));
    const core::Vec3 tip = grass_blade_vertex(blade, 1.0F, 0.0F);
    CHECK(tip.x == Approx(1.0F + (kGrassMaxLean * 0.5F)));
    CHECK(tip.y == Approx(2.5F));
    CHECK(tip.z == Approx(3.0F));
    const std::array<float, kGrassBladeVertexCount * 2> strip = grass_blade_vertices();
    CHECK(strip[(kGrassBladeVertexCount - 1) * 2] == 1.0F); // the tip
    for (const std::uint32_t index : grass_blade_indices()) {
        CHECK(index < kGrassBladeVertexCount);
    }
}

TEST_CASE("grass_push bends blades away from the character and keeps their length",
          "[scene_renderer][grass]") {
    const core::Vec3 base{1.0F, 0.0F, 0.0F};
    const core::Vec3 tip{1.0F, 0.6F, 0.0F};
    CHECK(grass_push(tip, base, {}) == tip);
    const GrassPusher full{.x = 0.8F, .z = 0.0F, .radius = 0.3F, .strength = 1.0F};
    const core::Vec3 pushed = grass_push(tip, base, std::span(&full, 1));
    CHECK(pushed.x > tip.x + 0.3F); // away from the pusher (+x)
    CHECK(pushed.z == Approx(0.0F).margin(1.0e-6));
    CHECK(glm::length(pushed - base) == Approx(0.6F));
    CHECK(grass_push(base, base, std::span(&full, 1)) == base); // the root stays
    // Half strength moves it less; beyond the reach, or at strength 0, it does not move.
    const GrassPusher half{.x = 0.8F, .z = 0.0F, .radius = 0.3F, .strength = 0.5F};
    const core::Vec3 half_pushed = grass_push(tip, base, std::span(&half, 1));
    CHECK(half_pushed.x > tip.x);
    CHECK(half_pushed.x < pushed.x);
    const GrassPusher far{.x = -0.5F, .z = 0.0F, .radius = 0.3F, .strength = 1.0F};
    CHECK(grass_push(tip, base, std::span(&far, 1)) == tip);
    const GrassPusher spent{.x = 0.8F, .z = 0.0F, .radius = 0.3F, .strength = 0.0F};
    CHECK(grass_push(tip, base, std::span(&spent, 1)) == tip);
    // Two equal pushers do not push further than one at full strength.
    const GrassPusher twice[] = {full, full};
    CHECK(grass_push(tip, base, twice).x == Approx(pushed.x));
}

TEST_CASE("the character's trail recovers over a second and holds while paused",
          "[scene_renderer][grass]") {
    GrassTrail trail;
    CHECK(trail.pushers(0.0).empty());
    // Walking along +x at 2 m/s for 3 s at 60 Hz.
    double time = 0.0;
    for (int frame = 0; frame <= 180; ++frame) {
        time = frame / 60.0;
        trail.record(static_cast<float>(2.0 * time), 0.0F, 0.3F, time);
        const std::vector<GrassPusher> pushers = trail.pushers(time);
        REQUIRE_FALSE(pushers.empty());
        REQUIRE(pushers.size() <= kMaxGrassPushers);
        CHECK(pushers.front().strength == 1.0F);
        CHECK(pushers.front().x == Approx(2.0 * time));
        for (const GrassPusher& pusher : pushers) {
            CHECK(pusher.strength > 0.0F);
            CHECK(pusher.strength <= 1.0F);
            CHECK(pusher.radius == 0.3F);
            // No pusher is more than a recovery behind the character.
            CHECK(pusher.x >= static_cast<float>(2.0 * (time - kGrassRecoverySeconds)) - 1.0e-3F);
        }
    }
    // Paused: the same clock gives the same pushers.
    const std::vector<GrassPusher> held = trail.pushers(time);
    trail.record(6.0F, 0.0F, 0.3F, time);
    const std::vector<GrassPusher> again = trail.pushers(time);
    REQUIRE(held.size() == again.size());
    for (std::size_t i = 0; i < held.size(); ++i) {
        CHECK(held[i].x == again[i].x);
        CHECK(held[i].strength == again[i].strength);
    }
    // Standing still, the trail recovers: after a second only the current position pushes fully.
    for (int frame = 1; frame <= 90; ++frame) {
        trail.record(6.0F, 0.0F, 0.3F, time + (frame / 60.0));
    }
    for (const GrassPusher& pusher : trail.pushers(time + 1.5)) {
        CHECK(pusher.x == Approx(6.0F));
    }
    // A clock that goes back (a new Play) starts over; reset clears.
    trail.record(0.0F, 0.0F, 0.3F, 0.0);
    CHECK(trail.pushers(0.0).size() == 2); // the position and its first sample
    trail.reset();
    CHECK(trail.empty());
    CHECK(trail.pushers(0.0).empty());
}

TEST_CASE("the grass buffer packs the heights and the weights after the arguments",
          "[scene_renderer][grass]") {
    const TestTerrain terrain;
    GrassInput input = grass_of(terrain);
    const GrassBufferLayout layout = build_grass_buffer(input);
    CHECK(layout.args_offset == 0);
    CHECK(layout.heights_offset >= rhi::kDrawIndexedIndirectCommandSize);
    CHECK(layout.weights_offset % 16 == 0);
    CHECK(layout.output_offset % 256 == 0);
    CHECK(layout.total_size == layout.output_offset + (std::uint64_t{kMaxGrassBlades} * 32));
    REQUIRE(layout.initial_bytes.size() == layout.output_offset);
    std::uint16_t sample = 0;
    std::memcpy(&sample, layout.initial_bytes.data() + layout.heights_offset + (5 * 2), 2);
    CHECK(sample == terrain.heights[5]);
    std::uint8_t rgba[4] = {};
    std::memcpy(rgba, layout.initial_bytes.data() + layout.weights_offset, 4);
    CHECK(rgba[1] == 255); // sample 0 is on the grass half
    input.weights = {};
    const GrassBufferLayout plain = build_grass_buffer(input);
    std::memcpy(rgba, plain.initial_bytes.data() + plain.weights_offset, 4);
    CHECK(rgba[0] == 255);
    CHECK(rgba[1] == 0);
    // The packed normal round-trips.
    const core::Vec3 normal = glm::normalize(core::Vec3(0.3F, 0.9F, -0.2F));
    const core::Vec3 unpacked = unpack_grass_normal(pack_grass_normal(normal));
    CHECK(unpacked.x == Approx(normal.x).margin(1.0e-4));
    CHECK(unpacked.y == Approx(normal.y).margin(1.0e-4));
    CHECK(unpacked.z == Approx(normal.z).margin(1.0e-4));
}

TEST_CASE("the grass record carries the settings, the grid, the offsets and the pushers",
          "[scene_renderer][grass]") {
    const TestTerrain terrain;
    GrassInput input = grass_of(terrain);
    const GrassPusher pushers[] = {{.x = 1.0F, .z = 2.0F, .radius = 0.3F, .strength = 1.0F},
                                   {.x = 0.5F, .z = 2.0F, .radius = 0.3F, .strength = 1.5F}};
    input.pushers = pushers;
    VegetationParams params{};
    const GrassBufferLayout layout = build_grass_buffer(input);
    fill_grass_params(params, input, layout, {0.0F, 3.0F, 0.0F}, 1.5F);
    CHECK((params.flags & kVegetationFlagGrass) != 0);
    CHECK(params.grass_density[1] == 40.0F);
    CHECK(params.grass_max_density == 40.0F);
    CHECK(params.grass_blade[1] == input.height_max);
    CHECK(params.grass_terrain[1] == terrain.translation.y);
    CHECK(params.grass_terrain[3] == terrain.spacing);
    CHECK(params.grass_view[0] == input.draw_distance);
    CHECK(params.grass_view[1] == Approx(grass_cell_size(input)));
    CHECK(params.grass_view[3] == terrain.height_scale);
    const GrassGrid grid = grass_grid(input, grass_cell_size(input), {0.0F, 3.0F, 0.0F});
    CHECK(params.grass_grid[0] == grid.origin_x);
    CHECK(params.grass_grid[3] == static_cast<std::int32_t>(grid.count_z));
    CHECK(params.grass_sample_count == terrain.n);
    CHECK(params.grass_heights_offset == layout.heights_offset);
    CHECK(params.grass_output_offset == layout.output_offset);
    CHECK(params.grass_capacity == kMaxGrassBlades);
    CHECK(params.grass_pusher_count == 2);
    CHECK(params.grass_pushers[1][0] == 0.5F);
    CHECK(params.grass_pushers[1][3] == 1.0F); // the strength is clamped
    CHECK(params.grass_shadow_margin == 1.5F);
    fill_grass_params(params, input, layout, {0.0F, 3.0F, 0.0F}, -2.0F);
    CHECK(params.grass_shadow_margin == 0.0F); // no negative or non-finite margin
    fill_grass_params(params, input, layout, {0.0F, 3.0F, 0.0F},
                      std::numeric_limits<float>::quiet_NaN());
    CHECK(params.grass_shadow_margin == 0.0F);
}

TEST_CASE("the grass shadow margin is the tallest blade's shadow length, bounded",
          "[scene_renderer][grass]") {
    // 0038:T005b: a sun overhead casts no horizontal shadow; at 45 degrees the shadow is as long
    // as the blade is tall; a low sun is capped; a sun at or below the horizon casts none.
    CHECK(grass_shadow_margin(0.6F, {0.0F, -1.0F, 0.0F}) == Approx(0.0F).margin(1.0e-6));
    CHECK(grass_shadow_margin(0.6F, {1.0F, -1.0F, 0.0F}) == Approx(0.6F));
    CHECK(grass_shadow_margin(0.6F, {0.0F, -2.0F, 2.0F}) == Approx(0.6F)); // not normalized
    const float elevation = 30.0F * std::numbers::pi_v<float> / 180.0F;
    CHECK(grass_shadow_margin(0.5F, {std::cos(elevation), -std::sin(elevation), 0.0F}) ==
          Approx(0.5F / std::tan(elevation)));
    CHECK(grass_shadow_margin(0.6F, {1.0F, -0.01F, 0.0F}) == kGrassMaxShadowMargin);
    CHECK(grass_shadow_margin(0.6F, {1.0F, 0.0F, 0.0F}) == 0.0F);
    CHECK(grass_shadow_margin(0.6F, {1.0F, 0.5F, 0.0F}) == 0.0F);
    CHECK(grass_shadow_margin(0.6F, {0.0F, 0.0F, 0.0F}) == 0.0F);
    CHECK(grass_shadow_margin(0.0F, {1.0F, -1.0F, 0.0F}) == 0.0F);
    CHECK(grass_shadow_margin(std::numeric_limits<float>::infinity(), {1.0F, -1.0F, 0.0F}) == 0.0F);
}

namespace {

class GrassRecorder final : public rhi::CommandList {
public:
    std::vector<std::string> labels;
    void begin_label(std::string_view name) override {
        labels.emplace_back(name);
    }

    struct Indirect {
        rhi::BufferHandle buffer;
        std::uint64_t offset;
        rhi::PipelineHandle pipeline;
        std::uint64_t instance_offset;
    };
    std::vector<rhi::ComputeJobDesc> compute_binds;
    std::vector<Indirect> indirect;
    std::vector<std::array<std::uint32_t, 3>> dispatches;
    std::vector<std::pair<rhi::ResourceState, rhi::ResourceState>> barriers;
    rhi::PipelineHandle bound_pipeline{};
    std::uint64_t stream1_offset = 0;

    void transition_swapchain_image(rhi::SwapchainImageBarrier) override {}
    void begin_rendering(const float*, rhi::ImageHandle, float) override {}
    void end_rendering() override {}
    void begin_shadow_rendering(rhi::ImageHandle, std::uint32_t, std::uint32_t, float) override {}
    void begin_offscreen_rendering(const rhi::OffscreenRenderingDesc&) override {}
    void bind_pipeline(rhi::PipelineHandle pipeline) override {
        bound_pipeline = pipeline;
    }
    void bind_vertex_buffer(rhi::BufferHandle) override {}
    void bind_vertex_buffers(std::uint32_t first, std::span<const rhi::BufferHandle> buffers,
                             std::span<const std::uint64_t> offsets) override {
        if (first <= 1 && first + buffers.size() > 1) {
            stream1_offset = offsets[1 - first];
        }
    }
    void bind_index_buffer(rhi::BufferHandle) override {}
    void draw(std::uint32_t) override {}
    void draw_indexed(std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) override {}
    void draw_indexed_indirect(rhi::BufferHandle buffer, std::uint64_t offset, std::uint32_t,
                               std::uint32_t) override {
        indirect.push_back({buffer, offset, bound_pipeline, stream1_offset});
    }
    void push_constants(rhi::PipelineHandle, const void*, std::uint32_t) override {}
    void transition_image(rhi::ImageHandle, rhi::ResourceState, rhi::ResourceState) override {}
    void transition_image(rhi::ImageHandle, const rhi::ImageSubresourceRange&, rhi::ResourceState,
                          rhi::ResourceState) override {}
    void dispatch(std::uint32_t x, std::uint32_t y, std::uint32_t z) override {
        dispatches.push_back({x, y, z});
    }
    void bind_compute_resources(rhi::PipelineHandle, const rhi::ComputeJobDesc& job) override {
        compute_binds.push_back(job);
    }
    void bind_pass_inputs(rhi::PipelineHandle, const rhi::PassInputs&) override {}
    void memory_barrier(rhi::ResourceState before, rhi::ResourceState after) override {
        barriers.emplace_back(before, after);
    }
};

SceneRendererDesc grass_renderer_desc() {
    SceneRendererDesc desc;
    desc.color_format = rhi::Format::R8G8B8A8_SRGB;
    desc.light_culling = true;
    return desc;
}

FrameInput grass_frame(const VegetationInput* vegetation) {
    FrameInput input;
    input.render_width = 128;
    input.render_height = 128;
    input.camera = camera_at({0.0F, 3.0F, 0.0F}, {0.0F, 0.0F, -10.0F});
    input.vegetation = vegetation;
    return input;
}

} // namespace

TEST_CASE("the scene renderer generates the grass and draws it indirectly with the grass stage",
          "[scene_renderer][grass]") {
    test::CountingDevice device;
    SceneRenderer renderer(device, grass_renderer_desc());
    const TestTerrain terrain;
    GrassInput grass = grass_of(terrain);
    VegetationInput vegetation;
    vegetation.revision = 1;
    vegetation.grass = &grass;

    renderer.begin_frame(grass_frame(&vegetation));
    CHECK(renderer.frame_stats().grass_uploaded);
    CHECK(renderer.frame_stats().grass_cells > 0);
    CHECK(renderer.frame_stats().vegetation_instances == 0);
    VegetationParams params{};
    REQUIRE(device.vegetation_bytes().size() == sizeof(params));
    std::memcpy(&params, device.vegetation_bytes().data(), sizeof(params));
    CHECK(params.flags == kVegetationFlagGrass); // grass, no plants
    CHECK(params.grass_density[1] == 40.0F);

    GrassRecorder cmd;
    renderer.record_prepasses(cmd);
    renderer.record_scene(cmd, {});
    REQUIRE_FALSE(cmd.labels.empty());
    CHECK(cmd.labels.front() == "Grass generation");
    const auto grass_bind =
        std::ranges::find_if(cmd.compute_binds, [](const rhi::ComputeJobDesc& job) {
            return job.storage_buffer.buffer.valid();
        });
    REQUIRE(grass_bind != cmd.compute_binds.end());
    const rhi::BufferHandle buffer = grass_bind->storage_buffer.buffer;
    REQUIRE(cmd.indirect.size() == 1);
    const GrassBufferLayout layout = build_grass_buffer(grass);
    CHECK(cmd.indirect[0].buffer == buffer);
    CHECK(cmd.indirect[0].offset == layout.args_offset);
    CHECK(cmd.indirect[0].instance_offset == layout.output_offset);
    // The reset and the clamp (one group each) and the grid's dispatch in 8 x 8 groups.
    const std::uint32_t groups_x =
        (static_cast<std::uint32_t>(params.grass_grid[2]) + kGrassGroupSide - 1) / kGrassGroupSide;
    CHECK(std::ranges::count(cmd.dispatches, std::array<std::uint32_t, 3>{1, 1, 1}) >= 2);
    CHECK(std::ranges::any_of(cmd.dispatches, [&](const std::array<std::uint32_t, 3>& d) {
        return d[0] == groups_x && d[2] == 1;
    }));
    const auto has = [&](rhi::ResourceState before, rhi::ResourceState after) {
        return std::ranges::find(cmd.barriers, std::pair{before, after}) != cmd.barriers.end();
    };
    CHECK(has(rhi::ResourceState::IndirectArgumentRead, rhi::ResourceState::ComputeWrite));
    CHECK(has(rhi::ResourceState::ComputeWrite, rhi::ResourceState::IndirectArgumentRead));
    CHECK(has(rhi::ResourceState::ComputeWrite, rhi::ResourceState::VertexBufferRead));
    // The draw's vertex stage is the grass blades'.
    std::ifstream stream(default_shader_directory() / "grass.vert.slang.spv", std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(stream), {}};
    REQUIRE_FALSE(bytes.empty());
    CHECK(device.vertex_shader_hash(cmd.indirect[0].pipeline) ==
          std::hash<std::string_view>{}(bytes));
    // The terrain's data reached the buffer.
    const std::vector<std::uint8_t>& stored = device.bytes(buffer);
    REQUIRE(stored.size() == layout.total_size);
    std::uint16_t sample = 0;
    std::memcpy(&sample, stored.data() + layout.heights_offset + (7 * 2), 2);
    CHECK(sample == terrain.heights[7]);

    // The same terrain revision keeps the buffer; a new one rebuilds it.
    renderer.begin_frame(grass_frame(&vegetation));
    CHECK_FALSE(renderer.frame_stats().grass_uploaded);
    grass.terrain_revision = 2;
    renderer.begin_frame(grass_frame(&vegetation));
    CHECK(renderer.frame_stats().grass_uploaded);
}

TEST_CASE("no grass, zero densities or grass that cannot be drawn generate and draw nothing",
          "[scene_renderer][grass]") {
    test::CountingDevice device;
    SceneRenderer renderer(device, grass_renderer_desc());
    const TestTerrain terrain;
    VegetationInput vegetation;
    vegetation.revision = 1;
    const auto draws_of = [&]() {
        renderer.begin_frame(grass_frame(&vegetation));
        GrassRecorder cmd;
        renderer.record_prepasses(cmd);
        renderer.record_scene(cmd, {});
        return cmd.indirect.size();
    };
    CHECK(draws_of() == 0); // no grass input
    CHECK(device.vegetation_uploads() == 0);

    GrassInput grass = grass_of(terrain);
    grass.layer_density = {0.0F, 0.0F, 0.0F, 0.0F};
    vegetation.grass = &grass;
    CHECK(draws_of() == 0);
    CHECK(renderer.frame_stats().grass_cells == 0);

    grass = grass_of(terrain);
    grass.heights = grass.heights.first(3); // not the terrain's size
    CHECK(draws_of() == 0);

    // Out of reach: the camera is far from the terrain.
    grass = grass_of(terrain);
    grass.translation = {500.0F, 0.0F, 0.0F};
    CHECK(draws_of() == 0);
    CHECK(renderer.frame_stats().grass_cells == 0);
}

TEST_CASE("the grass casts the sun's shadows into the cascades it can reach",
          "[scene_renderer][grass][shadows]") {
    // 0038:T005b: with a shadowing sun the generated blades are also drawn, indirectly from the
    // same arguments and output, by the grass caster stage into each cascade that starts within
    // the grass draw distance plus the shadow margin, and the record carries the sun's margin.
    test::CountingDevice device;
    SceneRenderer renderer(device, grass_renderer_desc());
    const TestTerrain terrain;
    GrassInput grass = grass_of(terrain);
    VegetationInput vegetation;
    vegetation.revision = 1;
    vegetation.grass = &grass;
    lighting::LightData sun;
    sun.type = static_cast<std::uint32_t>(lighting::LightType::Directional);
    sun.position_or_direction[0] = 1.0F;
    sun.position_or_direction[1] = -1.0F;
    sun.intensity = 3.0F;
    const lighting::LightData lights[] = {sun};
    FrameInput frame = grass_frame(&vegetation);
    frame.lights = lights;

    renderer.begin_frame(frame);
    VegetationParams params{};
    REQUIRE(device.vegetation_bytes().size() == sizeof(params));
    std::memcpy(&params, device.vegetation_bytes().data(), sizeof(params));
    CHECK(params.grass_shadow_margin ==
          Approx(grass_shadow_margin(grass.height_max, {1.0F, -1.0F, 0.0F})));
    GrassRecorder cmd;
    renderer.record_prepasses(cmd);
    renderer.record_scene(cmd, {});
    const auto hash_of = [](const char* name) {
        std::ifstream stream(default_shader_directory() / name, std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>(stream), {}};
        REQUIRE_FALSE(bytes.empty());
        return std::hash<std::string_view>{}(bytes);
    };
    const std::size_t caster = hash_of("grass_shadow.vert.slang.spv");
    const std::size_t lit = hash_of("grass.vert.slang.spv");
    const GrassBufferLayout layout = build_grass_buffer(grass);
    std::size_t casters = 0;
    std::size_t lit_draws = 0;
    for (const GrassRecorder::Indirect& draw : cmd.indirect) {
        CHECK(draw.offset == layout.args_offset);
        CHECK(draw.instance_offset == layout.output_offset);
        const std::size_t stage = device.vertex_shader_hash(draw.pipeline);
        casters += stage == caster ? 1 : 0;
        lit_draws += stage == lit ? 1 : 0;
    }
    CHECK(lit_draws == 1);
    CHECK(casters >= 1); // the first cascade starts at the camera
    CHECK(casters <= shadows::kCascadeCount);
    CHECK(casters + lit_draws == cmd.indirect.size());
    CHECK(renderer.frame_stats().grass_shadow_cascades == casters);
    // The casters are recorded before the lit draw (the cascades come first).
    CHECK(device.vertex_shader_hash(cmd.indirect.back().pipeline) == lit);

    // Without shadows the grass casts nothing and the view culling has no margin.
    frame.shadows_enabled = false;
    renderer.begin_frame(frame);
    std::memcpy(&params, device.vegetation_bytes().data(), sizeof(params));
    CHECK(params.grass_shadow_margin == 0.0F);
    GrassRecorder unshadowed;
    renderer.record_prepasses(unshadowed);
    renderer.record_scene(unshadowed, {});
    CHECK(unshadowed.indirect.size() == 1);
    CHECK(renderer.frame_stats().grass_shadow_cascades == 0);
}
