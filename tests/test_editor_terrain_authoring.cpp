// 0037:T003 (ADR-0035 sections 4 and 5): the editor's terrain authoring, window-free: create and
// Add Component (one terrain per scene), regenerate, resize, import, apply rules, layer maps and
// settings, each one undo step that restores exactly; values kept in the range the scene loader
// accepts; save/load and Play/Stop keep the authored terrain unchanged.

#include <aurore/assets/height_image.hpp>
#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/procedural/terrain_generation.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/terrain_data.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../editor/edit_history.hpp"
#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/terrain_authoring.hpp"
#include "project_test_support.hpp"

using namespace aurore;
using aurore::ecs::Entity;
using aurore::test::TempDir;
using aurore::world::Terrain;

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr std::uint32_t kSmall = 65;

// A root entity with a Transform.
Entity make_root(scene_io::Scene& scene) {
    const Entity entity = scene.registry().create();
    scene.registry().emplace<world::Transform>(entity, world::Transform{});
    return entity;
}

// A root entity with a small generated terrain, the history cleared afterwards.
Entity make_small_terrain(scene_io::Scene& scene, editor::EditHistory& history) {
    const Entity entity = make_root(scene);
    REQUIRE(editor::add_terrain(scene.registry(), history, entity).ok);
    REQUIRE(editor::set_terrain_sample_count(scene.registry(), history, entity, kSmall).ok);
    history.clear();
    return entity;
}

Terrain& terrain_of(scene_io::Scene& scene, Entity entity) {
    return scene.registry().get<Terrain>(entity);
}

core::HeightImage ramp_image(std::uint32_t side) {
    core::HeightImage image{.width = side, .height = side, .samples = {}};
    image.samples.resize(static_cast<std::size_t>(side) * side);
    for (std::uint32_t z = 0; z < side; ++z) {
        for (std::uint32_t x = 0; x < side; ++x) {
            image.samples[(static_cast<std::size_t>(z) * side) + x] =
                static_cast<std::uint16_t>((x * 65535U) / (side - 1));
        }
    }
    return image;
}

void no_prepare(scene_io::Scene& /*scene*/) {}

} // namespace

TEST_CASE("clamped terrain settings are valid and keep each rule range ordered",
          "[editor][terrain]") {
    Terrain terrain;
    terrain.spacing = kNaN;
    terrain.height_scale = -5.0F;
    terrain.layers[0].tiling_meters = 0.0F;
    terrain.layers[1].blend_contrast = 3.0F;
    terrain.rules.rock_slope_min_degrees = 95.0F;
    terrain.rules.rock_slope_max_degrees = 10.0F;
    terrain.rules.grass_height_min = 0.5F;
    terrain.rules.grass_height_max = 0.5F;
    terrain.generator.octaves = 40;
    terrain.generator.persistence = 1.0F;
    terrain.generator.lacunarity = kNaN;
    editor::clamp_terrain_settings(terrain);

    CHECK(terrain.spacing == Terrain{}.spacing);
    CHECK(terrain.height_scale == editor::kMinAuthoredTerrainHeightScale);
    CHECK(terrain.layers[0].tiling_meters == editor::kMinAuthoredTerrainTiling);
    CHECK(terrain.layers[1].blend_contrast == 1.0F);
    // The min wins: it leaves room for the gap and the max follows it.
    CHECK(terrain.rules.rock_slope_min_degrees == 90.0F - editor::kMinTerrainSlopeGapDegrees);
    CHECK(terrain.rules.rock_slope_max_degrees == 90.0F);
    CHECK(terrain.rules.grass_height_max == 0.5F + editor::kMinTerrainHeightGap);
    CHECK(terrain.generator.octaves == world::kMaxTerrainOctaves);
    CHECK(terrain.generator.persistence == editor::kMaxAuthoredTerrainPersistence);
    CHECK(terrain.generator.lacunarity == world::TerrainGenerator{}.lacunarity);
    CHECK(world::validate_terrain_settings(terrain).has_value());
}

TEST_CASE("Create > Terrain makes one selected root terrain entity in one undo step",
          "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;

    const Entity created = editor::create_terrain_entity(scene, history, selection);
    REQUIRE(created != ecs::kNullEntity);
    CHECK(selection.selected(scene.registry()) == created);
    CHECK(history.undo_count() == 1);
    REQUIRE(scene.registry().has<Terrain>(created));
    REQUIRE(scene.registry().has<ecs::Name>(created));
    CHECK(scene.registry().get<ecs::Name>(created).value == editor::kTerrainEntityName);
    CHECK(scene.registry().has<world::Transform>(created));
    CHECK(world::validate_terrain(terrain_of(scene, created)).has_value());
    CHECK(terrain_of(scene, created) == procedural::make_generated_terrain(Terrain{}));
    CHECK(world::colliding_terrain(scene.registry()) == created);
    CHECK_FALSE(editor::terrain_status_message(scene.registry(), created).has_value());

    // One terrain per scene.
    CHECK(editor::create_terrain_entity(scene, history, selection) == ecs::kNullEntity);
    CHECK(history.undo_count() == 1);

    REQUIRE(history.undo(scene, selection));
    CHECK_FALSE(world::choose_terrain(scene.registry()).found);
    REQUIRE(history.redo(scene, selection));
    const world::TerrainChoice choice = world::choose_terrain(scene.registry());
    REQUIRE(choice.found);
    CHECK(terrain_of(scene, choice.entity) == procedural::make_generated_terrain(Terrain{}));
}

TEST_CASE("Add Component > Terrain and its removal are one undo step each, one per scene",
          "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity first = make_root(scene);
    const Entity second = make_root(scene);

    REQUIRE(editor::add_terrain(scene.registry(), history, first).ok);
    CHECK(history.undo_count() == 1);
    CHECK_FALSE(editor::add_terrain(scene.registry(), history, first).ok);
    const editor::TerrainAuthoringResult refused =
        editor::add_terrain(scene.registry(), history, second);
    CHECK_FALSE(refused.ok);
    CHECK(refused.message.find("one terrain per scene") != std::string::npos);
    CHECK_FALSE(scene.registry().has<Terrain>(second));
    CHECK(history.undo_count() == 1);

    const Terrain added = terrain_of(scene, first);
    REQUIRE(editor::remove_terrain(scene.registry(), history, first).ok);
    CHECK_FALSE(scene.registry().has<Terrain>(first));
    CHECK_FALSE(editor::remove_terrain(scene.registry(), history, first).ok);
    CHECK(history.undo_count() == 2);

    REQUIRE(history.undo(scene, selection));
    CHECK(terrain_of(scene, first) == added);
    REQUIRE(history.undo(scene, selection));
    CHECK_FALSE(scene.registry().has<Terrain>(first));
    REQUIRE(history.redo(scene, selection));
    CHECK(terrain_of(scene, first) == added);
}

TEST_CASE("settings interactions are one undo step that keeps the terrain's data",
          "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity entity = make_small_terrain(scene, history);
    const Terrain original = terrain_of(scene, entity);

    // One drag: several frames of changes, one entry.
    history.begin_edit<aurore::world::Terrain>(scene.registry(), entity, terrain_of(scene, entity));
    terrain_of(scene, entity).spacing = 1.5F;
    terrain_of(scene, entity).spacing = 2.0F;
    terrain_of(scene, entity).layers[2].tiling_meters = 9.0F;
    history.end_edit<aurore::world::Terrain>(scene.registry());
    CHECK(history.undo_count() == 1);
    // A settings entry holds no heights or weights.
    CHECK(history.undo_bytes() < original.heights.size());

    // A drag that changes nothing records nothing.
    history.begin_edit<aurore::world::Terrain>(scene.registry(), entity, terrain_of(scene, entity));
    history.end_edit<aurore::world::Terrain>(scene.registry());
    CHECK(history.undo_count() == 1);

    REQUIRE(history.undo(scene, selection));
    CHECK(terrain_of(scene, entity) == original);
    REQUIRE(history.redo(scene, selection));
    CHECK(terrain_of(scene, entity).spacing == 2.0F);
    CHECK(terrain_of(scene, entity).layers[2].tiling_meters == 9.0F);
    CHECK(terrain_of(scene, entity).heights == original.heights);
    CHECK(terrain_of(scene, entity).weights == original.weights);
}

TEST_CASE("a layer map is set and cleared as one undo step each", "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity entity = make_small_terrain(scene, history);
    const core::AssetId texture = core::AssetId::generate();

    REQUIRE(editor::set_terrain_layer_texture(scene.registry(), history, entity,
                                              world::kTerrainRockLayer,
                                              editor::TerrainLayerMap::Normal, texture)
                .ok);
    CHECK(terrain_of(scene, entity).layers[world::kTerrainRockLayer].normal == texture);
    CHECK(editor::terrain_layer_map(terrain_of(scene, entity).layers[world::kTerrainRockLayer],
                                    editor::TerrainLayerMap::Normal) == texture);
    CHECK_FALSE(editor::set_terrain_layer_texture(scene.registry(), history, entity,
                                                  world::kTerrainLayerCount,
                                                  editor::TerrainLayerMap::Normal, texture)
                    .ok);
    REQUIRE(editor::set_terrain_layer_texture(
                scene.registry(), history, entity, world::kTerrainRockLayer,
                editor::TerrainLayerMap::Normal, core::AssetId::null())
                .ok);
    CHECK(history.undo_count() == 2);
    REQUIRE(history.undo(scene, selection));
    CHECK(terrain_of(scene, entity).layers[world::kTerrainRockLayer].normal == texture);
    REQUIRE(history.undo(scene, selection));
    CHECK(terrain_of(scene, entity).layers[world::kTerrainRockLayer].normal.is_null());
}

TEST_CASE("Regenerate and a new size replace the data in one undo step each", "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity entity = make_small_terrain(scene, history);
    const Terrain original = terrain_of(scene, entity);

    // Unchanged generator settings: nothing to do.
    CHECK(editor::regenerate_terrain(scene.registry(), history, entity).ok);
    CHECK(history.undo_count() == 0);

    terrain_of(scene, entity).generator.seed = 99;
    REQUIRE(editor::regenerate_terrain(scene.registry(), history, entity).ok);
    CHECK(history.undo_count() == 1);
    CHECK(terrain_of(scene, entity).heights != original.heights);
    Terrain expected = original;
    expected.generator.seed = 99;
    CHECK(terrain_of(scene, entity) ==
          procedural::make_generated_terrain(editor::terrain_settings(expected)));
    // A data entry counts its heights and weights.
    CHECK(history.undo_bytes() > original.heights.size() * 2);

    REQUIRE(history.undo(scene, selection));
    CHECK(terrain_of(scene, entity).heights == original.heights);
    CHECK(terrain_of(scene, entity).weights == original.weights);
    CHECK(terrain_of(scene, entity).generator.seed == 99); // the seed edit was not recorded here

    REQUIRE(editor::set_terrain_sample_count(scene.registry(), history, entity, 129).ok);
    CHECK(terrain_of(scene, entity).sample_count == 129);
    CHECK(terrain_of(scene, entity).heights.size() == static_cast<std::size_t>(129) * 129);
    CHECK(world::validate_terrain(terrain_of(scene, entity)).has_value());
    CHECK_FALSE(editor::set_terrain_sample_count(scene.registry(), history, entity, 100).ok);
    CHECK(editor::set_terrain_sample_count(scene.registry(), history, entity, 129).ok);
    CHECK(history.undo_count() == 1);
    REQUIRE(history.undo(scene, selection));
    CHECK(terrain_of(scene, entity).sample_count == kSmall);
    CHECK(terrain_of(scene, entity).heights == original.heights);
}

TEST_CASE("Import Height Map takes the image's size and samples in one undo step",
          "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity entity = make_small_terrain(scene, history);
    const Terrain original = terrain_of(scene, entity);

    const core::HeightImage image = ramp_image(129);
    REQUIRE(editor::import_terrain_heights(scene.registry(), history, entity, image).ok);
    const Terrain& imported = terrain_of(scene, entity);
    CHECK(imported.sample_count == 129);
    CHECK(world::validate_terrain(imported).has_value());
    REQUIRE(world::make_imported_terrain(editor::terrain_settings(original), image).has_value());
    CHECK(imported == *world::make_imported_terrain(editor::terrain_settings(original), image));
    CHECK(history.undo_count() == 1);

    // A non-square image and a side that is not 2^k + 1 are refused and change nothing.
    core::HeightImage wide = ramp_image(65);
    wide.width = 129;
    wide.samples.resize(static_cast<std::size_t>(129) * 65);
    CHECK_FALSE(editor::import_terrain_heights(scene.registry(), history, entity, wide).ok);
    CHECK_FALSE(
        editor::import_terrain_heights(scene.registry(), history, entity, ramp_image(100)).ok);
    CHECK(history.undo_count() == 1);

    REQUIRE(history.undo(scene, selection));
    CHECK(terrain_of(scene, entity) == original);

    // The file form: a raw .r16 and a missing file.
    const TempDir dir("aurore-editor-terrain");
    const std::filesystem::path r16 = dir.root / "ramp.r16";
    {
        std::ofstream file(r16, std::ios::binary);
        for (const std::uint16_t sample : image.samples) {
            file.put(static_cast<char>(sample & 0xFFU));
            file.put(static_cast<char>(sample >> 8U));
        }
    }
    REQUIRE(editor::import_terrain_file(scene.registry(), history, entity, r16).ok);
    CHECK(terrain_of(scene, entity).sample_count == 129);
    CHECK_FALSE(
        editor::import_terrain_file(scene.registry(), history, entity, dir.root / "none.r16").ok);
    CHECK(history.undo_count() == 1);
}

TEST_CASE("Apply Rules refills painted weights in one undo step", "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity entity = make_small_terrain(scene, history);
    const Terrain ruled = terrain_of(scene, entity);

    CHECK(editor::apply_terrain_rules_action(scene.registry(), history, entity).ok);
    CHECK(history.undo_count() == 0); // already matching

    // Weights as a brush would leave them: all dirt.
    std::vector<std::uint8_t>& weights = terrain_of(scene, entity).weights;
    for (std::size_t i = 0; i < weights.size(); i += 4) {
        weights[i] = 255;
        weights[i + 1] = 0;
        weights[i + 2] = 0;
        weights[i + 3] = 0;
    }
    const std::vector<std::uint8_t> painted = weights;
    REQUIRE(editor::apply_terrain_rules_action(scene.registry(), history, entity).ok);
    CHECK(terrain_of(scene, entity).weights == ruled.weights);
    CHECK(history.undo_count() == 1);
    REQUIRE(history.undo(scene, selection));
    CHECK(terrain_of(scene, entity).weights == painted);

    // New thresholds then Apply Rules: the weights follow the rules.
    terrain_of(scene, entity).rules.rock_slope_min_degrees = 5.0F;
    terrain_of(scene, entity).rules.rock_slope_max_degrees = 6.0F;
    REQUIRE(editor::apply_terrain_rules_action(scene.registry(), history, entity).ok);
    Terrain expected = terrain_of(scene, entity);
    world::apply_terrain_rules(expected);
    CHECK(terrain_of(scene, entity).weights == expected.weights);
    CHECK(terrain_of(scene, entity).weights != ruled.weights);
}

TEST_CASE("the Inspector explains a terrain that is not drawn", "[editor][terrain]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    const Entity drawn = make_small_terrain(scene, history);
    CHECK_FALSE(editor::terrain_status_message(scene.registry(), drawn).has_value());

    // A second terrain loaded from a file (the editor never authors one) is ignored.
    const Entity extra = make_root(scene);
    scene.registry().emplace<Terrain>(extra, terrain_of(scene, drawn));
    const std::optional<std::string> ignored =
        editor::terrain_status_message(scene.registry(), extra);
    REQUIRE(ignored.has_value());
    CHECK(ignored->find("one terrain per scene") != std::string::npos);
    scene.registry().remove<Terrain>(extra);

    // A child is not drawn.
    const Entity parent = make_root(scene);
    scene.set_parent(drawn, parent);
    const std::optional<std::string> child =
        editor::terrain_status_message(scene.registry(), drawn);
    REQUIRE(child.has_value());
    CHECK(child->find("root") != std::string::npos);
    CHECK_FALSE(editor::terrain_status_message(scene.registry(), parent).has_value());
}

TEST_CASE("an authored terrain saves, loads and survives Play/Stop unchanged",
          "[editor][terrain]") {
    auto scene = std::make_unique<scene_io::Scene>();
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity entity = make_small_terrain(*scene, history);
    Terrain& terrain = terrain_of(*scene, entity);
    terrain.spacing = 0.75F;
    terrain.layers[1].tiling_meters = 3.0F;
    terrain.layers[2].triplanar = true;
    terrain.rules.grass_height_max = 0.9F;
    terrain.generator.seed = 5;
    REQUIRE(editor::regenerate_terrain(scene->registry(), history, entity).ok);
    const Terrain authored = terrain_of(*scene, entity);

    const TempDir dir("aurore-editor-terrain-save");
    const std::filesystem::path path = dir.root / "authored.json";
    REQUIRE(scene->save(path));
    scene_io::Scene loaded;
    REQUIRE(loaded.load(path));
    const world::TerrainChoice choice = world::choose_terrain(loaded.registry());
    REQUIRE(choice.found);
    CHECK(loaded.registry().get<Terrain>(choice.entity) == authored);

    editor::PlaySession session;
    REQUIRE(session.play(scene, selection, no_prepare).status == editor::PlayStartStatus::Started);
    CHECK(world::colliding_terrain(scene->registry()).has_value());
    REQUIRE(session.stop(scene, selection));
    const world::TerrainChoice restored = world::choose_terrain(scene->registry());
    REQUIRE(restored.found);
    CHECK(scene->registry().get<Terrain>(restored.entity) == authored);
}
