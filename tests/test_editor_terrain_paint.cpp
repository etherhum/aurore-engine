// 0037:T003b (ADR-0035 section 4): terrain layer painting, window-free: the renormalisation of a
// sample's weights into bytes summing to 255, the paint kernel, one paint stroke as one undo entry
// of its dirty rectangle's weights (undo and redo restore exactly) and the tool's press/release
// controller with the Paint brush.

#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/terrain_data.hpp>

#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>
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
using editor::TerrainLayerShares;
using editor::TerrainSampleRect;

namespace {

using Bytes = std::array<std::uint8_t, world::kTerrainLayerCount>;

constexpr std::uint32_t kSide = 65; // 64 m wide at 1 m spacing, centred: x and z in [-32, 32]
constexpr std::uint32_t kGrass = world::kTerrainGrassLayer;
constexpr std::uint32_t kRock = world::kTerrainRockLayer;

// A flat terrain whose every sample is all dirt.
Terrain dirt_terrain() {
    Terrain settings{};
    settings.sample_count = kSide;
    settings.spacing = 1.0F;
    settings.height_scale = 100.0F;
    Terrain terrain = procedural::make_generated_terrain(settings);
    terrain.heights.assign(static_cast<std::size_t>(kSide) * kSide, 32768);
    terrain.weights.assign(static_cast<std::size_t>(kSide) * kSide * world::kTerrainLayerCount, 0);
    for (std::size_t i = 0; i < terrain.weights.size(); i += world::kTerrainLayerCount) {
        terrain.weights[i + world::kTerrainDirtLayer] = 255;
    }
    return terrain;
}

Bytes weights_at(const Terrain& terrain, std::uint32_t x, std::uint32_t z) {
    const std::size_t base =
        ((static_cast<std::size_t>(z) * kSide) + x) * world::kTerrainLayerCount;
    return {terrain.weights[base], terrain.weights[base + 1], terrain.weights[base + 2],
            terrain.weights[base + 3]};
}

int sum(const Bytes& bytes) {
    return std::accumulate(bytes.begin(), bytes.end(), 0);
}

// Every sample's weights sum to 255.
bool all_normalised(const Terrain& terrain) {
    for (std::uint32_t z = 0; z < kSide; ++z) {
        for (std::uint32_t x = 0; x < kSide; ++x) {
            if (sum(weights_at(terrain, x, z)) != 255) {
                return false;
            }
        }
    }
    return true;
}

Entity add_terrain(scene_io::Scene& scene, Terrain terrain) {
    const Entity entity = scene.registry().create();
    scene.registry().emplace<world::Transform>(entity, world::Transform{});
    scene.registry().emplace<Terrain>(entity, std::move(terrain));
    return entity;
}

editor::CursorRay down_at(float x, float z) {
    return {.origin = Vec3{x, 500.0F, z}, .direction = Vec3{0.0F, -1.0F, 0.0F}};
}

} // namespace

TEST_CASE("layer shares renormalise into weight bytes summing to 255", "[editor][terrain]") {
    CHECK(editor::quantize_terrain_weights({1.0, 0.0, 0.0, 0.0}) == Bytes{255, 0, 0, 0});
    CHECK(editor::quantize_terrain_weights({0.0, 0.0, 2.0, 0.0}) == Bytes{0, 0, 255, 0});
    // Unnormalised shares are scaled to their sum.
    CHECK(editor::quantize_terrain_weights({1.0, 1.0, 0.0, 0.0}) == Bytes{128, 127, 0, 0});
    CHECK(editor::quantize_terrain_weights({3.0, 3.0, 3.0, 0.0}) == Bytes{85, 85, 85, 0});
    // Largest remainder: 255 / 4 = 63.75 each, three units go to the first three layers.
    CHECK(editor::quantize_terrain_weights({1.0, 1.0, 1.0, 1.0}) == Bytes{64, 64, 64, 63});
    // Negative, non-finite or all-zero shares never produce bytes that do not sum to 255.
    CHECK(editor::quantize_terrain_weights({-1.0, 0.5, 0.5, 0.0}) == Bytes{0, 128, 127, 0});
    CHECK(editor::quantize_terrain_weights(
              {std::numeric_limits<double>::quiet_NaN(), 0.0, 1.0, 0.0}) == Bytes{0, 0, 255, 0});
    CHECK(editor::quantize_terrain_weights({0.0, 0.0, 0.0, 0.0}) == Bytes{255, 0, 0, 0});
    for (int a = 0; a <= 20; ++a) {
        for (int b = 0; b <= 20; ++b) {
            const Bytes bytes = editor::quantize_terrain_weights(
                {static_cast<double>(a) * 0.37, static_cast<double>(b) * 0.11, 0.05, 0.0});
            CHECK(sum(bytes) == 255);
        }
    }

    // Bytes read back as shares round-trip exactly.
    const Bytes stored{10, 200, 45, 0};
    const TerrainLayerShares shares = editor::terrain_layer_shares(stored);
    CHECK(shares[1] == Approx(200.0 / 255.0));
    CHECK(editor::quantize_terrain_weights(shares) == stored);
    // All-zero bytes read as the first layer alone.
    CHECK(editor::terrain_layer_shares(Bytes{}) == TerrainLayerShares{1.0, 0.0, 0.0, 0.0});
}

TEST_CASE("painting moves the layer's share towards 1 and keeps the sum", "[editor][terrain]") {
    TerrainLayerShares shares{0.5, 0.25, 0.25, 0.0};
    editor::paint_layer_shares(shares, kRock, 0.5);
    CHECK(shares[0] == Approx(0.25));
    CHECK(shares[1] == Approx(0.125));
    CHECK(shares[kRock] == Approx(0.625));
    CHECK(shares[0] + shares[1] + shares[2] + shares[3] == Approx(1.0));
    // A full amount makes the layer the only one; no amount changes nothing.
    TerrainLayerShares full = shares;
    editor::paint_layer_shares(full, kGrass, 1.0);
    CHECK(full == TerrainLayerShares{0.0, 1.0, 0.0, 0.0});
    TerrainLayerShares none = shares;
    editor::paint_layer_shares(none, kGrass, 0.0);
    CHECK(none == shares);
    // Out of range amounts are clamped; an invalid layer or amount does nothing.
    TerrainLayerShares over = shares;
    editor::paint_layer_shares(over, kGrass, 4.0);
    CHECK(over == TerrainLayerShares{0.0, 1.0, 0.0, 0.0});
    TerrainLayerShares invalid = shares;
    editor::paint_layer_shares(invalid, world::kTerrainLayerCount, 0.5);
    editor::paint_layer_shares(invalid, kGrass, std::numeric_limits<double>::quiet_NaN());
    CHECK(invalid == shares);
}

TEST_CASE("paint settings keep the layer in range", "[editor][terrain]") {
    const editor::SculptSettings clamped =
        editor::clamp_sculpt_settings({.brush = SculptBrush::Paint, .layer = 7});
    CHECK(clamped.brush == SculptBrush::Paint);
    CHECK(clamped.layer == editor::SculptSettings{}.layer);
    CHECK(editor::clamp_sculpt_settings({.brush = SculptBrush::Paint, .layer = kRock}).layer ==
          kRock);
}

TEST_CASE("a paint stroke paints the layer under the brush and leaves the heights alone",
          "[editor][terrain]") {
    Terrain terrain = dirt_terrain();
    const std::vector<std::uint16_t> heights = terrain.heights;
    editor::TerrainSculptStroke stroke(Entity{1, 0}, terrain,
                                       {.brush = SculptBrush::Paint,
                                        .radius = 4.0F,
                                        .strength = 1.0F,
                                        .falloff = 0.5F,
                                        .layer = kGrass},
                                       {});
    const TerrainSampleRect changed = stroke.stroke_to(terrain, {.x = 0.0F, .z = 0.0F}, 0.1F);
    REQUIRE_FALSE(changed.empty());
    CHECK(terrain.heights == heights);
    CHECK(all_normalised(terrain));

    // Full weight at the centre: 1 - exp(-10 x 1 x 0.1) = 63 % grass.
    const Bytes centre = weights_at(terrain, 32, 32);
    CHECK(centre[kGrass] == 161);
    CHECK(centre[world::kTerrainDirtLayer] == 94);
    // The falloff paints less towards the edge, nothing beyond the radius.
    CHECK(weights_at(terrain, 35, 32)[kGrass] > 0);
    CHECK(weights_at(terrain, 35, 32)[kGrass] < centre[kGrass]);
    CHECK(weights_at(terrain, 36, 32)[kGrass] == 0);
    CHECK(weights_at(terrain, 28, 32)[kGrass] == 0);
    // Samples closer than the radius: 29-35 on each axis.
    CHECK(changed == TerrainSampleRect{.x = 29, .z = 29, .width = 7, .depth = 7});

    // Holding the brush tends to the layer alone.
    for (int i = 0; i < 20; ++i) {
        stroke.stroke_to(terrain, {.x = 0.0F, .z = 0.0F}, 0.1F);
    }
    CHECK(weights_at(terrain, 32, 32) == Bytes{0, 255, 0, 0});
    CHECK(all_normalised(terrain));

    // Painting another layer over it takes from what is there.
    editor::TerrainSculptStroke rock(Entity{1, 0}, terrain,
                                     {.brush = SculptBrush::Paint,
                                      .radius = 2.0F,
                                      .strength = 1.0F,
                                      .falloff = 0.0F,
                                      .layer = kRock},
                                     {});
    rock.stroke_to(terrain, {.x = 0.0F, .z = 0.0F}, 0.05F);
    const Bytes mixed = weights_at(terrain, 32, 32);
    CHECK(mixed[kRock] > 0);
    CHECK(mixed[kGrass] > 0);
    CHECK(mixed[world::kTerrainDirtLayer] == 0);
    CHECK(all_normalised(terrain));
}

TEST_CASE("small paint dabs accumulate instead of rounding away", "[editor][terrain]") {
    Terrain terrain = dirt_terrain();
    editor::TerrainSculptStroke stroke(Entity{1, 0}, terrain,
                                       {.brush = SculptBrush::Paint,
                                        .radius = 2.0F,
                                        .strength = editor::kMinSculptStrength,
                                        .falloff = 0.0F,
                                        .layer = kGrass},
                                       {});
    // One dab: 1 - exp(-10 x 0.01 x 0.001) of 255 is far below one byte.
    CHECK(stroke.stroke_to(terrain, {.x = 0.0F, .z = 0.0F}, 0.001F).empty());
    for (int i = 0; i < 2000; ++i) {
        stroke.stroke_to(terrain, {.x = 0.0F, .z = 0.0F}, 0.001F);
    }
    // 2001 ms at strength 0.01: 1 - exp(-0.2) = 18 % grass.
    CHECK(weights_at(terrain, 32, 32)[kGrass] == Approx(46).margin(1));
}

TEST_CASE("a paint stroke is one undo entry of its rectangle's weights that undo and redo restore "
          "exactly",
          "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity entity = add_terrain(scene, dirt_terrain());
    Terrain& terrain = scene.registry().get<Terrain>(entity);
    const std::vector<std::uint8_t> original = terrain.weights;
    const std::vector<std::uint16_t> heights = terrain.heights;

    editor::TerrainSculptStroke stroke(
        entity, terrain, {.brush = SculptBrush::Paint, .radius = 3.0F, .layer = kRock}, {});
    stroke.stroke_to(terrain, {.x = 0.0F, .z = 0.0F}, 0.1F);
    stroke.stroke_to(terrain, {.x = 6.0F, .z = 0.0F}, 0.1F);
    const std::vector<std::uint8_t> painted = terrain.weights;
    const TerrainSampleRect dirty = stroke.dirty();
    REQUIRE_FALSE(dirty.empty());
    REQUIRE(stroke.finish(terrain, history));
    CHECK(history.undo_count() == 1);
    // The entry holds the rectangle's weights twice (plus its fixed size), not the terrain's.
    CHECK(history.undo_bytes() >= dirty.samples() * world::kTerrainLayerCount * 2);
    CHECK(history.undo_bytes() < original.size());
    CHECK_FALSE(stroke.finish(terrain, history));

    REQUIRE(history.undo(scene, selection));
    CHECK(scene.registry().get<Terrain>(entity).weights == original);
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.registry().get<Terrain>(entity).weights == painted);
    REQUIRE(history.undo(scene, selection));
    CHECK(scene.registry().get<Terrain>(entity).weights == original);
    CHECK(scene.registry().get<Terrain>(entity).heights == heights);

    // A paint stroke that changes nothing records nothing.
    editor::TerrainSculptStroke idle(entity, scene.registry().get<Terrain>(entity),
                                     {.brush = SculptBrush::Paint}, {});
    CHECK_FALSE(idle.finish(scene.registry().get<Terrain>(entity), history));
}

TEST_CASE("a weights entry is refused on mismatched data or another terrain size",
          "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity entity = add_terrain(scene, dirt_terrain());
    const TerrainSampleRect rect{.x = 1, .z = 2, .width = 2, .depth = 1};
    const std::vector<std::uint8_t> dirt{255, 0, 0, 0, 255, 0, 0, 0};
    const std::vector<std::uint8_t> grass{0, 255, 0, 0, 0, 255, 0, 0};
    // Mismatched sizes, an empty rectangle or equal weights record nothing.
    history.record_terrain_weights(entity, kSide, rect, dirt, dirt);
    history.record_terrain_weights(entity, kSide, rect, {255, 0, 0, 0}, grass);
    history.record_terrain_weights(entity, kSide, {}, {}, {});
    CHECK(history.undo_count() == 0);
    history.record_terrain_weights(entity, kSide, rect, dirt, grass);
    CHECK(history.undo_count() == 1);
    REQUIRE(history.undo(scene, selection));
    REQUIRE(history.redo(scene, selection));
    const Terrain& terrain = scene.registry().get<Terrain>(entity);
    CHECK(weights_at(terrain, 1, 2) == Bytes{0, 255, 0, 0});
    CHECK(weights_at(terrain, 2, 2) == Bytes{0, 255, 0, 0});
    CHECK(weights_at(terrain, 3, 2) == Bytes{255, 0, 0, 0});
    CHECK(weights_at(terrain, 1, 1) == Bytes{255, 0, 0, 0});

    // The terrain is replaced by a bigger one: the entry cannot be replayed.
    Terrain bigger{};
    bigger.sample_count = 129;
    scene.registry().get<Terrain>(entity) = procedural::make_generated_terrain(bigger);
    CHECK_FALSE(history.undo(scene, selection));
}

TEST_CASE("the tool paints from a press on the terrain to the release", "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    const Entity entity = add_terrain(scene, dirt_terrain());
    const Terrain original = scene.registry().get<Terrain>(entity);
    editor::TerrainToolState tool;
    tool.active = true;
    tool.settings = {
        .brush = SculptBrush::Paint, .radius = 3.0F, .strength = 1.0F, .layer = kGrass};

    editor::TerrainToolFrame frame =
        editor::update_terrain_tool(tool, scene, history, down_at(0.0F, 0.0F), true, true, 0.1F);
    CHECK(frame.changed);
    REQUIRE(tool.stroke.has_value());
    frame =
        editor::update_terrain_tool(tool, scene, history, down_at(2.0F, 0.0F), false, true, 0.1F);
    CHECK(frame.changed);
    frame = editor::update_terrain_tool(tool, scene, history, std::nullopt, false, false, 0.1F);
    CHECK(frame.end.ended);
    CHECK(frame.end.recorded);
    CHECK(frame.end.settings.brush == SculptBrush::Paint);
    CHECK(frame.end.settings.layer == kGrass);
    // A paint stroke does not change the heights, so Play's collision needs no rebuild.
    CHECK_FALSE(frame.end.heights_changed());
    CHECK(history.undo_count() == 1);

    const Terrain& painted = scene.registry().get<Terrain>(entity);
    CHECK(weights_at(painted, 32, 32)[kGrass] > 0);
    CHECK(painted.heights == original.heights);

    // A sculpt stroke's end reports changed heights.
    tool.settings.brush = SculptBrush::Raise;
    editor::update_terrain_tool(tool, scene, history, down_at(0.0F, 0.0F), true, true, 0.1F);
    const editor::TerrainStrokeEnd sculpt = editor::finish_terrain_stroke(tool);
    CHECK(sculpt.recorded);
    CHECK(sculpt.heights_changed());

    editor::SelectionState selection;
    while (history.undo(scene, selection)) {
    }
    CHECK(scene.registry().get<Terrain>(entity) == original);
}
