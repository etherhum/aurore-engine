// 0037:T003a (ADR-0035 section 4): terrain sculpting, window-free: the brush falloff, the surface
// height and the ray march against the height field, the raise, lower, smooth and flatten kernels,
// one stroke as one undo entry holding its dirty rectangle (undo and redo restore exactly), and the
// tool's press/drag/release controller.

#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/terrain_data.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <limits>
#include <optional>
#include <vector>

#include "../editor/edit_history.hpp"
#include "../editor/placement.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/terrain_sculpt.hpp"

using namespace aurore;
using aurore::core::Vec3;
using aurore::ecs::Entity;
using aurore::world::Terrain;
using Catch::Approx;
using editor::SculptBrush;
using editor::SculptSettings;
using editor::TerrainPoint;
using editor::TerrainSampleRect;

namespace {

constexpr std::uint32_t kSide = 65; // 64 m wide at 1 m spacing, centred: x and z in [-32, 32]
constexpr float kScale = 100.0F;
constexpr std::uint16_t kMid = 32768;

// A flat terrain at kMid (about 50 m), valid data.
Terrain flat_terrain(std::uint16_t level = kMid) {
    Terrain settings{};
    settings.sample_count = kSide;
    settings.spacing = 1.0F;
    settings.height_scale = kScale;
    Terrain terrain = procedural::make_generated_terrain(settings);
    terrain.heights.assign(static_cast<std::size_t>(kSide) * kSide, level);
    return terrain;
}

std::uint16_t& sample(Terrain& terrain, std::uint32_t x, std::uint32_t z) {
    return terrain.heights[(static_cast<std::size_t>(z) * kSide) + x];
}

float meters(std::uint16_t value) {
    return static_cast<float>(value) / 65535.0F * kScale;
}

Entity add_terrain(scene_io::Scene& scene, Vec3 translation, Terrain terrain) {
    const Entity entity = scene.registry().create();
    scene.registry().emplace<world::Transform>(entity, world::Transform{.position = translation});
    scene.registry().emplace<Terrain>(entity, std::move(terrain));
    return entity;
}

editor::CursorRay down_at(float x, float z) {
    return {.origin = Vec3{x, 500.0F, z}, .direction = Vec3{0.0F, -1.0F, 0.0F}};
}

} // namespace

TEST_CASE("the brush falloff is full inside, smooth to the radius and zero beyond",
          "[editor][terrain]") {
    CHECK(editor::sculpt_falloff_weight(0.0F, 8.0F, 0.5F) == 1.0F);
    CHECK(editor::sculpt_falloff_weight(4.0F, 8.0F, 0.5F) == 1.0F);
    CHECK(editor::sculpt_falloff_weight(6.0F, 8.0F, 0.5F) == Approx(0.5F));
    CHECK(editor::sculpt_falloff_weight(8.0F, 8.0F, 0.5F) == 0.0F);
    CHECK(editor::sculpt_falloff_weight(9.0F, 8.0F, 0.5F) == 0.0F);
    // A hard brush is full up to its edge; a soft one falls from its centre.
    CHECK(editor::sculpt_falloff_weight(7.9F, 8.0F, 0.0F) == 1.0F);
    CHECK(editor::sculpt_falloff_weight(4.0F, 8.0F, 1.0F) == Approx(0.5F));
    float previous = 1.0F;
    for (int step = 0; step < 32; ++step) {
        const float w = editor::sculpt_falloff_weight(static_cast<float>(step) * 0.25F, 8.0F, 0.7F);
        CHECK(w <= previous);
        previous = w;
    }
    CHECK(editor::sculpt_falloff_weight(std::numeric_limits<float>::quiet_NaN(), 8.0F, 0.5F) ==
          0.0F);
}

TEST_CASE("sculpt settings are clamped into their ranges", "[editor][terrain]") {
    const SculptSettings clamped = editor::clamp_sculpt_settings(
        {.brush = static_cast<SculptBrush>(9), .radius = 0.0F, .strength = 5.0F, .falloff = -1.0F});
    CHECK(clamped.brush == SculptBrush::Raise);
    CHECK(clamped.radius == editor::kMinSculptRadius);
    CHECK(clamped.strength == editor::kMaxSculptStrength);
    CHECK(clamped.falloff == 0.0F);
    const SculptSettings nan = editor::clamp_sculpt_settings(
        {.radius = std::numeric_limits<float>::quiet_NaN(), .falloff = 2.0F});
    CHECK(nan.radius == SculptSettings{}.radius);
    CHECK(nan.falloff == 1.0F);
}

TEST_CASE("the surface height follows the samples and the cells' diagonal", "[editor][terrain]") {
    Terrain terrain = flat_terrain(0);
    // One raised sample at (33, 33), local (1, 1).
    sample(terrain, 33, 33) = 65535;
    CHECK(editor::terrain_height_at(terrain, 1.0F, 1.0F) == Approx(kScale));
    CHECK(editor::terrain_height_at(terrain, 0.0F, 0.0F) == Approx(0.0F));
    // Cell (32, 32) splits along (32, 32)-(33, 33): its centre is on the diagonal (half way up);
    // the cell's other corners are on the ground, so off the diagonal the height drops linearly.
    CHECK(editor::terrain_height_at(terrain, 0.5F, 0.5F) == Approx(kScale * 0.5F));
    CHECK(editor::terrain_height_at(terrain, 0.75F, 0.25F) == Approx(kScale * 0.25F));
    CHECK(editor::terrain_height_at(terrain, 0.25F, 0.75F) == Approx(kScale * 0.25F));
    // The edges are inside; beyond them is nothing.
    CHECK(editor::terrain_height_at(terrain, 32.0F, -32.0F).has_value());
    CHECK_FALSE(editor::terrain_height_at(terrain, 32.5F, 0.0F).has_value());
    CHECK_FALSE(editor::terrain_height_at(terrain, std::nanf(""), 0.0F).has_value());
}

TEST_CASE("the ray march finds the surface from above, at the terrain's translation",
          "[editor][terrain]") {
    Terrain terrain = flat_terrain();
    // A ridge along x = 10 (local), so an oblique ray hits it before the flat part.
    for (std::uint32_t z = 0; z < kSide; ++z) {
        sample(terrain, 42, z) = 65535;
    }
    const Vec3 translation{100.0F, -20.0F, 50.0F};
    const float flat = meters(kMid);

    // Straight down at local (-5, 3).
    const auto down = editor::raycast_terrain(terrain, translation, Vec3{95.0F, 200.0F, 53.0F},
                                              Vec3{0.0F, -1.0F, 0.0F}, 1000.0F);
    REQUIRE(down.has_value());
    CHECK(down->local.x == Approx(-5.0F));
    CHECK(down->local.z == Approx(3.0F));
    CHECK(down->world.y == Approx(flat - 20.0F).margin(1e-3));
    CHECK(down->distance == Approx(200.0F - (flat - 20.0F)).margin(1e-3));

    // Obliquely towards +x from local x = -20, 30 m above the flat part: the ridge's slope
    // (from x = 9 to 10) is met first. The hit lies on the surface.
    const Vec3 origin = translation + Vec3{-20.0F, flat + 30.0F, 0.0F};
    const Vec3 direction = glm::normalize(Vec3{1.0F, -0.5F, 0.0F});
    const auto oblique = editor::raycast_terrain(terrain, translation, origin, direction, 1000.0F);
    REQUIRE(oblique.has_value());
    CHECK(oblique->local.x > 9.0F);
    CHECK(oblique->local.x < 10.0F);
    const float surface =
        editor::terrain_height_at(terrain, oblique->local.x, oblique->local.z).value();
    CHECK(oblique->world.y - translation.y == Approx(surface).margin(1e-3));
    CHECK((origin + (direction * oblique->distance)).y == Approx(oblique->world.y).margin(0.01));

    // Away from the terrain, beside it, too short or from below going up: no hit.
    CHECK_FALSE(
        editor::raycast_terrain(terrain, translation, origin, Vec3{0.0F, 1.0F, 0.0F}, 1000.0F));
    CHECK_FALSE(editor::raycast_terrain(terrain, translation, Vec3{200.0F, 100.0F, 50.0F},
                                        Vec3{0.0F, -1.0F, 0.0F}, 1000.0F));
    CHECK_FALSE(editor::raycast_terrain(terrain, translation, Vec3{95.0F, 200.0F, 53.0F},
                                        Vec3{0.0F, -1.0F, 0.0F}, 10.0F));
    CHECK_FALSE(editor::raycast_terrain(terrain, translation, Vec3{95.0F, -30.0F, 53.0F},
                                        Vec3{0.0F, 1.0F, 0.0F}, 1000.0F));
    CHECK_FALSE(editor::raycast_terrain(terrain, translation, Vec3{95.0F, 200.0F, 53.0F},
                                        Vec3{0.0F}, 1000.0F));
}

TEST_CASE("raise and lower move the surface by strength x radius per second under the brush",
          "[editor][terrain]") {
    Terrain terrain = flat_terrain();
    const SculptSettings settings{
        .brush = SculptBrush::Raise, .radius = 4.0F, .strength = 0.5F, .falloff = 0.5F};
    editor::TerrainSculptStroke stroke(Entity{1, 0}, terrain, settings, {});
    const TerrainSampleRect changed = stroke.stroke_to(terrain, {.x = 0.0F, .z = 0.0F}, 0.05F);
    // Centre sample (32, 32): +0.5 x 4 x 0.05 = 0.1 m.
    CHECK(meters(sample(terrain, 32, 32)) - meters(kMid) == Approx(0.1F).margin(2e-3));
    // Inside the full-weight core (2 m) the same; at the radius nothing.
    CHECK(sample(terrain, 34, 32) == sample(terrain, 32, 32));
    CHECK(sample(terrain, 36, 32) == kMid);
    CHECK(sample(terrain, 32, 28) == kMid);
    // Between, less.
    CHECK(sample(terrain, 35, 32) > kMid);
    CHECK(sample(terrain, 35, 32) < sample(terrain, 32, 32));
    // The changed rectangle is within the radius.
    CHECK(changed.x >= 28);
    CHECK(changed.x + changed.width <= 37);
    CHECK(changed.z >= 28);
    CHECK(changed.z + changed.depth <= 37);
    CHECK(stroke.dirty() == changed);

    // Lower by the same amount comes back to the start; a long lower stops at zero.
    Terrain lowered = flat_terrain(1000);
    editor::TerrainSculptStroke lower(
        Entity{1, 0}, lowered, {.brush = SculptBrush::Lower, .radius = 4.0F, .strength = 1.0F}, {});
    for (int i = 0; i < 100; ++i) {
        lower.stroke_to(lowered, {.x = 0.0F, .z = 0.0F}, 0.1F);
    }
    CHECK(sample(lowered, 32, 32) == 0);
}

TEST_CASE("small dabs accumulate instead of rounding away", "[editor][terrain]") {
    Terrain terrain = flat_terrain();
    editor::TerrainSculptStroke stroke(
        Entity{1, 0}, terrain,
        {.brush = SculptBrush::Raise, .radius = 1.0F, .strength = 0.01F, .falloff = 0.0F}, {});
    // 0.01 x 1 x 0.001 = 1e-5 m per dab, under a 16-bit step (about 1.5 mm): 1000 dabs make 1 cm.
    for (int i = 0; i < 1000; ++i) {
        stroke.stroke_to(terrain, {.x = 0.0F, .z = 0.0F}, 0.001F);
    }
    CHECK(meters(sample(terrain, 32, 32)) - meters(kMid) == Approx(0.01F).margin(2e-3));
}

TEST_CASE("smooth flattens a spike and flatten levels to the stroke's start height",
          "[editor][terrain]") {
    Terrain spiky = flat_terrain();
    sample(spiky, 32, 32) = 65535;
    editor::TerrainSculptStroke smooth(
        Entity{1, 0}, spiky, {.brush = SculptBrush::Smooth, .radius = 3.0F, .strength = 1.0F}, {});
    smooth.stroke_to(spiky, {.x = 0.0F, .z = 0.0F}, 0.1F);
    CHECK(sample(spiky, 32, 32) < 65535);
    CHECK(sample(spiky, 32, 32) > kMid);
    CHECK(sample(spiky, 33, 32) > kMid); // the spike spreads to its neighbours
    CHECK(sample(spiky, 40, 40) == kMid);

    // Flatten from a start on a 10 m step: the low side rises toward it, never past it.
    Terrain step = flat_terrain(0);
    for (std::uint32_t z = 0; z < kSide; ++z) {
        for (std::uint32_t x = 32; x < kSide; ++x) {
            sample(step, x, z) = 6554; // 10 m
        }
    }
    editor::TerrainSculptStroke flatten(
        Entity{1, 0}, step, {.brush = SculptBrush::Flatten, .radius = 6.0F, .strength = 1.0F},
        {.x = 5.0F, .z = 0.0F});
    for (int i = 0; i < 50; ++i) {
        flatten.stroke_to(step, {.x = 0.0F, .z = 0.0F}, 0.1F);
    }
    CHECK(sample(step, 30, 32) == 6554);
    CHECK(sample(step, 34, 32) == 6554);
    CHECK(sample(step, 20, 32) == 0); // outside the brush
}

TEST_CASE("a fast cursor move dabs continuously along its path", "[editor][terrain]") {
    Terrain terrain = flat_terrain();
    editor::TerrainSculptStroke stroke(
        Entity{1, 0}, terrain,
        {.brush = SculptBrush::Raise, .radius = 2.0F, .strength = 1.0F, .falloff = 0.0F}, {});
    stroke.stroke_to(terrain, {.x = -20.0F, .z = 0.0F}, 0.05F);
    stroke.stroke_to(terrain, {.x = 20.0F, .z = 0.0F}, 0.05F);
    for (std::uint32_t x = 12; x <= 52; ++x) {
        CHECK(sample(terrain, x, 32) > kMid);
    }
    const TerrainSampleRect dirty = stroke.dirty();
    // Samples closer than the radius to the path: x from 11 to 53, z from 31 to 33.
    CHECK(dirty.x == 11);
    CHECK(dirty.width == 43);
    CHECK(dirty.z == 31);
    CHECK(dirty.depth == 3);
}

TEST_CASE("a stroke is one undo entry of its dirty rectangle that undo and redo restore exactly",
          "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity entity = add_terrain(scene, Vec3{0.0F}, flat_terrain());
    Terrain& terrain = scene.registry().get<Terrain>(entity);
    const std::vector<std::uint16_t> original = terrain.heights;

    editor::TerrainSculptStroke stroke(entity, terrain,
                                       {.brush = SculptBrush::Raise, .radius = 3.0F}, {});
    stroke.stroke_to(terrain, {.x = 0.0F, .z = 0.0F}, 0.1F);
    stroke.stroke_to(terrain, {.x = 6.0F, .z = 0.0F}, 0.1F);
    const std::vector<std::uint16_t> sculpted = terrain.heights;
    const TerrainSampleRect dirty = stroke.dirty();
    REQUIRE_FALSE(dirty.empty());
    REQUIRE(stroke.finish(terrain, history));
    CHECK(history.undo_count() == 1);
    // The entry holds the rectangle twice, not the terrain.
    CHECK(history.undo_bytes() < original.size() * sizeof(std::uint16_t));
    CHECK(history.undo_bytes() >= dirty.samples() * 4);
    // Spent: a second finish records nothing.
    CHECK_FALSE(stroke.finish(terrain, history));
    CHECK(history.undo_count() == 1);

    REQUIRE(history.undo(scene, selection));
    CHECK(scene.registry().get<Terrain>(entity).heights == original);
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.registry().get<Terrain>(entity).heights == sculpted);
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.registry().get<Terrain>(entity).heights == original);

    // A stroke that changes nothing records nothing.
    editor::TerrainSculptStroke idle(entity, scene.registry().get<Terrain>(entity), {}, {});
    CHECK_FALSE(idle.finish(scene.registry().get<Terrain>(entity), history));
}

TEST_CASE("a heights entry is refused on a terrain of another size", "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity entity = add_terrain(scene, Vec3{0.0F}, flat_terrain());
    const TerrainSampleRect rect{.x = 1, .z = 2, .width = 2, .depth = 1};
    // Mismatched sizes or equal samples record nothing.
    history.record_terrain_heights(entity, kSide, rect, {1, 2}, {1, 2});
    history.record_terrain_heights(entity, kSide, rect, {1}, {1, 2});
    history.record_terrain_heights(entity, kSide, {}, {}, {});
    CHECK(history.undo_count() == 0);
    history.record_terrain_heights(entity, kSide, rect, {kMid, kMid}, {7, 9});
    CHECK(history.undo_count() == 1);
    REQUIRE(history.undo(scene, selection));
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.registry().get<Terrain>(entity).heights[(2 * kSide) + 1] == 7);
    CHECK(scene.registry().get<Terrain>(entity).heights[(2 * kSide) + 2] == 9);

    // The terrain is replaced by a bigger one: the entry cannot be replayed.
    Terrain bigger{};
    bigger.sample_count = 129;
    scene.registry().get<Terrain>(entity) = procedural::make_generated_terrain(bigger);
    CHECK_FALSE(history.undo(scene, selection));
}

TEST_CASE("the tool sculpts from a press on the terrain to the release", "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    const Entity entity = add_terrain(scene, Vec3{10.0F, 0.0F, 0.0F}, flat_terrain());
    const std::vector<std::uint16_t> original = scene.registry().get<Terrain>(entity).heights;
    editor::TerrainToolState tool;
    tool.settings = {.brush = SculptBrush::Raise, .radius = 3.0F, .strength = 1.0F};

    // Off: a press does nothing (the hover is still reported).
    editor::TerrainToolFrame frame =
        editor::update_terrain_tool(tool, scene, history, down_at(10.0F, 0.0F), true, true, 0.1F);
    CHECK(frame.hover.has_value());
    CHECK_FALSE(tool.stroke.has_value());

    // On: a press beside the terrain misses and starts nothing.
    tool.active = true;
    frame =
        editor::update_terrain_tool(tool, scene, history, down_at(100.0F, 0.0F), true, true, 0.1F);
    CHECK_FALSE(frame.hover.has_value());
    CHECK_FALSE(tool.stroke.has_value());

    // A press on it starts a stroke and dabs; holding dabs on; the release records one entry.
    frame =
        editor::update_terrain_tool(tool, scene, history, down_at(10.0F, 0.0F), true, true, 0.1F);
    CHECK(frame.changed);
    REQUIRE(tool.stroke.has_value());
    frame =
        editor::update_terrain_tool(tool, scene, history, down_at(12.0F, 0.0F), false, true, 0.1F);
    CHECK(frame.changed);
    // Dragged off the image: no ray, the stroke waits.
    frame = editor::update_terrain_tool(tool, scene, history, std::nullopt, false, true, 0.1F);
    CHECK_FALSE(frame.changed);
    CHECK(tool.stroke.has_value());
    frame = editor::update_terrain_tool(tool, scene, history, std::nullopt, false, false, 0.1F);
    CHECK(frame.end.ended);
    CHECK(frame.end.recorded);
    CHECK(frame.end.entity == entity);
    CHECK_FALSE(tool.stroke.has_value());
    CHECK(history.undo_count() == 1);
    CHECK(scene.registry().get<Terrain>(entity).heights[(32 * kSide) + 32] > kMid);

    // Turning the tool off mid-stroke ends it like a release.
    editor::update_terrain_tool(tool, scene, history, down_at(10.0F, 5.0F), true, true, 0.1F);
    tool.active = false;
    frame =
        editor::update_terrain_tool(tool, scene, history, down_at(10.0F, 5.0F), false, true, 0.1F);
    CHECK(frame.end.recorded);
    CHECK(history.undo_count() == 2);

    // finish_terrain_stroke records an open stroke (before undo, Stop or a load).
    tool.active = true;
    editor::update_terrain_tool(tool, scene, history, down_at(10.0F, 10.0F), true, true, 0.1F);
    CHECK(editor::finish_terrain_stroke(tool).recorded);
    CHECK(history.undo_count() == 3);
    CHECK_FALSE(editor::finish_terrain_stroke(tool).ended);

    editor::SelectionState selection;
    while (history.undo(scene, selection)) {
    }
    CHECK(scene.registry().get<Terrain>(entity).heights == original);

    // Another scene drops the open stroke unrecorded without touching it.
    editor::update_terrain_tool(tool, scene, history, down_at(10.0F, -5.0F), true, true, 0.1F);
    REQUIRE(tool.stroke.has_value());
    scene_io::Scene other;
    frame = editor::update_terrain_tool(tool, other, history, std::nullopt, false, true, 0.1F);
    CHECK(frame.end.ended);
    CHECK_FALSE(frame.end.recorded);
    CHECK_FALSE(tool.stroke.has_value());
    CHECK_FALSE(history.can_undo());
}

TEST_CASE("the brush outline is a closed circle on the surface, clamped to the terrain",
          "[editor][terrain]") {
    const Terrain terrain = flat_terrain();
    const Vec3 translation{0.0F, 5.0F, 0.0F};
    const std::vector<Vec3> ring =
        editor::terrain_brush_ring(terrain, translation, {.x = 0.0F, .z = 0.0F}, 4.0F, 16);
    REQUIRE(ring.size() == 17);
    CHECK(ring.front() == ring.back());
    for (const Vec3& point : ring) {
        CHECK(std::hypot(point.x, point.z) == Approx(4.0F));
        CHECK(point.y == Approx(5.0F + meters(kMid) + 0.05F).margin(1e-3));
    }
    const std::vector<Vec3> edge =
        editor::terrain_brush_ring(terrain, translation, {.x = 31.0F, .z = 0.0F}, 4.0F, 16);
    for (const Vec3& point : edge) {
        CHECK(point.x <= 32.0F);
    }
    CHECK(editor::terrain_brush_ring(terrain, translation, {}, 4.0F, 2).empty());
}
