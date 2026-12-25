// 0038:T004 (ADR-0037 sections 4, 5 and 7): the editor's vegetation authoring, window-free: create
// and Add Component (one vegetation per scene), plant types taken from a scene model, scatter by
// rules, the Add and Erase brushes, settings edits and the re-snap after terrain height edits, each
// one undo step that restores exactly; values kept in the loader's ranges; save/load byte-identical
// and Play/Stop restoring the vegetation.

#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/terrain_data.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../editor/edit_history.hpp"
#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/terrain_authoring.hpp"
#include "../editor/terrain_sculpt.hpp"
#include "../editor/vegetation_authoring.hpp"
#include "project_test_support.hpp"

using namespace aurore;
using aurore::ecs::Entity;
using aurore::test::TempDir;
using aurore::world::PlantInstance;
using aurore::world::Vegetation;

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

Entity make_root(scene_io::Scene& scene, core::Vec3 position = core::Vec3{0.0F}) {
    const Entity entity = scene.registry().create();
    scene.registry().emplace<world::Transform>(entity, world::Transform{.position = position});
    return entity;
}

// A root terrain of 65 samples (64 m wide, centred on the origin), the history cleared afterwards.
Entity make_terrain(scene_io::Scene& scene, editor::EditHistory& history) {
    const Entity entity = make_root(scene);
    REQUIRE(editor::add_terrain(scene.registry(), history, entity).ok);
    REQUIRE(editor::set_terrain_sample_count(scene.registry(), history, entity, 65).ok);
    history.clear();
    return entity;
}

// A model root with one mesh child (offset and rotated, with a material) and a grandchild of the
// same mesh; a second mesh elsewhere in the subtree is not part of the plant.
struct Model {
    Entity root;
    core::AssetId mesh;
    core::AssetId material;
};
Model make_model(scene_io::Scene& scene) {
    ecs::Registry& registry = scene.registry();
    Model model{.root = make_root(scene, core::Vec3{40.0F, 0.0F, 0.0F}),
                .mesh = core::AssetId::generate(),
                .material = core::AssetId::generate()};
    registry.emplace<ecs::Name>(model.root, ecs::Name{.value = "Bush"});
    const Entity trunk = registry.create();
    registry.emplace<world::Transform>(
        trunk, world::Transform{.position = {0.0F, 1.0F, 0.0F},
                                .rotation = glm::angleAxis(0.5F, core::Vec3{0.0F, 1.0F, 0.0F}),
                                .scale = {2.0F, 2.0F, 2.0F}});
    registry.emplace<world::MeshRenderer>(
        trunk, world::MeshRenderer{.mesh = model.mesh, .first_index = 0});
    registry.emplace<world::MaterialRef>(trunk, world::MaterialRef{.material = model.material});
    scene.set_parent(trunk, model.root);
    const Entity leaves = registry.create();
    registry.emplace<world::Transform>(leaves, world::Transform{.position = {0.0F, 0.5F, 0.0F}});
    registry.emplace<world::MeshRenderer>(
        leaves, world::MeshRenderer{.mesh = model.mesh, .first_index = 36});
    scene.set_parent(leaves, trunk);
    const Entity other = registry.create();
    registry.emplace<world::Transform>(other, world::Transform{});
    registry.emplace<world::MeshRenderer>(
        other, world::MeshRenderer{.mesh = core::AssetId::generate(), .first_index = 0});
    scene.set_parent(other, model.root);
    return model;
}

// A vegetation with the model's type, dense on every layer, the history cleared afterwards.
Entity make_vegetation(scene_io::Scene& scene, editor::EditHistory& history, const Model& model) {
    const Entity entity = make_root(scene);
    REQUIRE(editor::add_vegetation(scene.registry(), history, entity).ok);
    REQUIRE(editor::add_plant_type(scene.registry(), history, entity, model.root).ok);
    world::PlantType& type = scene.registry().get<Vegetation>(entity).plant_types[0];
    type.scatter.layer_density = {20.0F, 20.0F, 20.0F, 20.0F};
    type.scatter.slope_max_degrees = 90.0F;
    type.scatter.min_spacing = 0.5F;
    history.clear();
    return entity;
}

Vegetation& vegetation_of(scene_io::Scene& scene, Entity entity) {
    return scene.registry().get<Vegetation>(entity);
}

editor::CursorRay down_at(float x, float z) {
    return {.origin = core::Vec3{x, 500.0F, z}, .direction = core::Vec3{0.0F, -1.0F, 0.0F}};
}

std::vector<char> file_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Every plant over the terrain sits on its surface.
void check_on_surface(scene_io::Scene& scene, Entity terrain_entity,
                      const std::vector<PlantInstance>& plants) {
    const world::Terrain& terrain = scene.registry().get<world::Terrain>(terrain_entity);
    for (const PlantInstance& plant : plants) {
        // The terrain is centred on the origin: world and terrain-local XZ agree.
        const std::optional<float> height =
            world::terrain_height_at(terrain, plant.position[0], plant.position[2]);
        REQUIRE(height.has_value());
        CHECK(plant.position[1] == Catch::Approx(*height).margin(1e-3));
    }
}

void no_prepare(scene_io::Scene& /*scene*/) {}

} // namespace

TEST_CASE("clamped vegetation settings are valid and keep each range ordered",
          "[editor][vegetation]") {
    Vegetation vegetation;
    vegetation.plant_types.resize(1);
    world::PlantType& type = vegetation.plant_types[0];
    type.draw_distance = kNaN;
    type.stiffness = 4.0F;
    type.trunk.shape = physics::BoxShape{.half_extents = {0.0F, kNaN, -1.0F}};
    type.scatter.layer_density = {-1.0F, kNaN, 1e9F, 5.0F};
    type.scatter.slope_min_degrees = 80.0F;
    type.scatter.slope_max_degrees = 10.0F;
    type.scatter.height_min = 2.0F;
    type.scatter.scale_min = 0.0F;
    type.scatter.scale_max = kNaN;
    type.scatter.min_spacing = 1e6F;
    vegetation.grass.layer_density[0] = 1e6F;
    vegetation.grass.height_min = 0.0F;
    vegetation.grass.width_max = kNaN;
    vegetation.grass.color_variation = -2.0F;
    vegetation.grass.draw_distance = 1e6F;
    editor::clamp_vegetation_settings(vegetation);
    CHECK(world::validate_vegetation_settings(vegetation).has_value());
    CHECK(type.scatter.slope_min_degrees == 80.0F);
    CHECK(type.scatter.slope_max_degrees == 80.0F);
    CHECK(type.scatter.layer_density[3] == 5.0F);
    CHECK(vegetation.grass.draw_distance == world::kMaxGrassDrawDistance);
}

TEST_CASE("Create and Add Component make the scene's one vegetation as one undo step",
          "[editor][vegetation]") {
    auto scene = std::make_unique<scene_io::Scene>();
    editor::EditHistory history;
    editor::SelectionState selection;

    const Entity created = editor::create_vegetation_entity(*scene, history, selection);
    REQUIRE(created != ecs::kNullEntity);
    CHECK(scene->registry().has<Vegetation>(created));
    CHECK(scene->registry().get<ecs::Name>(created).value == "Vegetation");
    CHECK(selection.selected(scene->registry()) == created);
    CHECK(history.undo_count() == 1);
    CHECK(editor::create_vegetation_entity(*scene, history, selection) == ecs::kNullEntity);
    CHECK(history.undo_count() == 1);

    const Entity other = make_root(*scene);
    CHECK_FALSE(editor::add_vegetation(scene->registry(), history, other).ok);
    REQUIRE(history.undo(*scene, selection));
    CHECK_FALSE(world::choose_vegetation(scene->registry()).found);
    REQUIRE(editor::add_vegetation(scene->registry(), history, other).ok);
    CHECK_FALSE(editor::add_vegetation(scene->registry(), history, other).ok);
    CHECK(scene->registry().get<Vegetation>(other) == Vegetation{});

    // Removing keeps everything for the undo, instances included.
    vegetation_of(*scene, other).plant_types.resize(1);
    vegetation_of(*scene, other).instances.push_back(PlantInstance{.position = {1.0F, 2.0F, 3.0F}});
    const Vegetation full = vegetation_of(*scene, other);
    REQUIRE(editor::remove_vegetation(scene->registry(), history, other).ok);
    CHECK_FALSE(scene->registry().has<Vegetation>(other));
    REQUIRE(history.undo(*scene, selection));
    CHECK(vegetation_of(*scene, other) == full);
    REQUIRE(history.redo(*scene, selection));
    CHECK_FALSE(scene->registry().has<Vegetation>(other));
}

TEST_CASE("a plant type is taken from a scene model's mesh parts and materials",
          "[editor][vegetation]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    const Model model = make_model(scene);
    const Entity terrain = make_terrain(scene, history);

    const std::vector<editor::PlantModelCandidate> candidates =
        editor::plant_model_candidates(scene.registry());
    REQUIRE(candidates.size() == 1);
    CHECK(candidates[0].entity == model.root);
    CHECK(candidates[0].label == "Bush");
    static_cast<void>(terrain);

    const std::optional<world::PlantType> type =
        editor::plant_type_from_model(scene.registry(), model.root);
    REQUIRE(type.has_value());
    CHECK(type->name == "Bush");
    CHECK(type->mesh == model.mesh);
    REQUIRE(type->parts.size() == 2);
    const world::PlantPart& trunk = type->parts[0];
    CHECK(trunk.first_index == 0);
    CHECK(trunk.material == model.material);
    CHECK(trunk.position.y == Catch::Approx(1.0F));
    CHECK(trunk.scale.x == Catch::Approx(2.0F));
    CHECK(std::abs(glm::dot(trunk.rotation, glm::angleAxis(0.5F, core::Vec3{0.0F, 1.0F, 0.0F}))) ==
          Catch::Approx(1.0F));
    // The grandchild inherits the trunk's scale: 0.5 m up becomes 1 m.
    const world::PlantPart& leaves = type->parts[1];
    CHECK(leaves.first_index == 36);
    CHECK(leaves.material.is_null());
    CHECK(leaves.position.y == Catch::Approx(2.0F));
    CHECK(leaves.scale.y == Catch::Approx(2.0F));

    CHECK_FALSE(editor::plant_type_from_model(scene.registry(), make_root(scene)).has_value());
}

TEST_CASE("adding and removing a plant type are one undo step each", "[editor][vegetation]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Model model = make_model(scene);
    const Entity entity = make_root(scene);
    REQUIRE(editor::add_vegetation(scene.registry(), history, entity).ok);
    REQUIRE(editor::add_plant_type(scene.registry(), history, entity, model.root).ok);
    REQUIRE(editor::add_plant_type(scene.registry(), history, entity, model.root).ok);
    CHECK(vegetation_of(scene, entity).plant_types.size() == 2);
    CHECK_FALSE(editor::add_plant_type(scene.registry(), history, entity, make_root(scene)).ok);

    Vegetation& vegetation = vegetation_of(scene, entity);
    vegetation.instances = {PlantInstance{.plant_type = 0, .position = {1.0F, 0.0F, 0.0F}},
                            PlantInstance{.plant_type = 1, .position = {2.0F, 0.0F, 0.0F}},
                            PlantInstance{.plant_type = 0, .position = {3.0F, 0.0F, 0.0F}},
                            PlantInstance{.plant_type = 1, .position = {4.0F, 0.0F, 0.0F}}};
    const Vegetation before = vegetation;
    const std::size_t entries = history.undo_count();
    REQUIRE(editor::remove_plant_type(scene.registry(), history, entity, 0).ok);
    CHECK(history.undo_count() == entries + 1);
    const Vegetation& after = vegetation_of(scene, entity);
    REQUIRE(after.plant_types.size() == 1);
    REQUIRE(after.instances.size() == 2);
    CHECK(after.instances[0].plant_type == 0);
    CHECK(after.instances[0].position[0] == 2.0F);
    CHECK(after.instances[1].position[0] == 4.0F);
    CHECK(world::validate_vegetation(after).has_value());
    CHECK_FALSE(editor::remove_plant_type(scene.registry(), history, entity, 5).ok);

    REQUIRE(history.undo(scene, selection));
    CHECK(vegetation_of(scene, entity) == before);
    // Undoing the second add keeps the instances (a settings entry), then the first.
    REQUIRE(history.undo(scene, selection));
    CHECK(vegetation_of(scene, entity).plant_types.size() == 1);
    CHECK(vegetation_of(scene, entity).instances == before.instances);
}

TEST_CASE("Scatter by rules fills the drawn terrain as one exact undo step",
          "[editor][vegetation]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Model model = make_model(scene);
    const Entity entity = make_vegetation(scene, history, model);
    CHECK_FALSE(editor::scatter_by_rules(scene.registry(), history, entity, std::nullopt).ok);
    const Entity terrain = make_terrain(scene, history);

    // A plant of another kind outside the fill is kept.
    REQUIRE(editor::add_plant_type(scene.registry(), history, entity, model.root).ok);
    vegetation_of(scene, entity)
        .instances.push_back(PlantInstance{.plant_type = 1, .position = {5.0F, 0.0F, 5.0F}});
    history.clear();

    const editor::VegetationAuthoringResult result =
        editor::scatter_by_rules(scene.registry(), history, entity, 0U);
    REQUIRE(result.ok);
    CHECK(history.undo_count() == 1);
    const Vegetation filled = vegetation_of(scene, entity);
    CHECK(filled.instances.size() > 100);
    CHECK(filled.instances.front().plant_type == 1);
    check_on_surface(
        scene, terrain,
        std::vector<PlantInstance>(filled.instances.begin() + 1, filled.instances.end()));
    for (const PlantInstance& plant : filled.instances) {
        CHECK(std::abs(plant.position[0]) <= 32.001F);
        CHECK(std::abs(plant.position[2]) <= 32.001F);
    }

    // Filling again gives the same plants (deterministic) and records nothing.
    REQUIRE(editor::scatter_by_rules(scene.registry(), history, entity, 0U).ok);
    CHECK(vegetation_of(scene, entity) == filled);
    CHECK(history.undo_count() == 1);

    REQUIRE(history.undo(scene, selection));
    REQUIRE(vegetation_of(scene, entity).instances.size() == 1);
    CHECK(vegetation_of(scene, entity).instances[0].plant_type == 1);
    REQUIRE(history.redo(scene, selection));
    CHECK(vegetation_of(scene, entity) == filled);

    CHECK_FALSE(editor::scatter_by_rules(scene.registry(), history, entity, 7U).ok);
    const Entity second = make_root(scene);
    scene.registry().emplace<Vegetation>(second, vegetation_of(scene, entity));
    CHECK_FALSE(editor::scatter_by_rules(scene.registry(), history, second, std::nullopt).ok);
}

TEST_CASE("an instances entry rebuilds removals and appends exactly, duplicates included",
          "[editor][vegetation]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Entity entity = make_root(scene);
    Vegetation vegetation;
    vegetation.plant_types.resize(1);
    const PlantInstance a{.position = {1.0F, 0.0F, 0.0F}};
    const PlantInstance b{.position = {2.0F, 0.0F, 0.0F}};
    const PlantInstance c{.position = {3.0F, 0.0F, 0.0F}};
    vegetation.instances = {a, b, a, c, b};
    scene.registry().emplace<Vegetation>(entity, vegetation);
    const std::vector<PlantInstance> before = vegetation.instances;
    const std::vector<PlantInstance> after = {a, a, b, c, c};

    vegetation_of(scene, entity).instances = after;
    history.record_vegetation_instances(entity, before, after);
    history.record_vegetation_instances(entity, after, after);
    CHECK(history.undo_count() == 1);
    REQUIRE(history.undo(scene, selection));
    CHECK(vegetation_of(scene, entity).instances == before);
    REQUIRE(history.redo(scene, selection));
    CHECK(vegetation_of(scene, entity).instances == after);
    // A list that no longer has the recorded size refuses the replay and clears the history.
    vegetation_of(scene, entity).instances.push_back(a);
    CHECK_FALSE(history.undo(scene, selection));
    CHECK_FALSE(history.can_undo());
}

TEST_CASE("a settings interaction is one entry that keeps the instances", "[editor][vegetation]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Model model = make_model(scene);
    const Entity entity = make_vegetation(scene, history, model);
    vegetation_of(scene, entity).instances.push_back(PlantInstance{});
    const Vegetation before = vegetation_of(scene, entity);

    history.begin_edit<aurore::world::Vegetation>(scene.registry(), entity, before);
    vegetation_of(scene, entity).grass.height_max = 1.0F;
    vegetation_of(scene, entity).plant_types[0].stiffness = 0.9F;
    CHECK(history.edit_open<aurore::world::Vegetation>());
    history.end_edit<aurore::world::Vegetation>(scene.registry());
    CHECK(history.undo_count() == 1);
    vegetation_of(scene, entity).instances.push_back(PlantInstance{.position = {9.0F, 0, 0}});
    const std::vector<PlantInstance> instances = vegetation_of(scene, entity).instances;

    REQUIRE(history.undo(scene, selection));
    CHECK(vegetation_of(scene, entity).grass == before.grass);
    CHECK(vegetation_of(scene, entity).plant_types == before.plant_types);
    CHECK(vegetation_of(scene, entity).instances == instances);

    // An interaction that changes nothing records nothing.
    history.begin_edit<aurore::world::Vegetation>(scene.registry(), entity,
                                                  vegetation_of(scene, entity));
    history.end_edit<aurore::world::Vegetation>(scene.registry());
    CHECK(history.undo_count() == 0);
}

TEST_CASE("an Add or Erase brush stroke is one undo step", "[editor][vegetation]") {
    auto scene = std::make_unique<scene_io::Scene>();
    editor::EditHistory history;
    editor::SelectionState selection;
    const Model model = make_model(*scene);
    const Entity entity = make_vegetation(*scene, history, model);
    const Entity terrain = make_terrain(*scene, history);
    editor::PlantToolState tool;
    tool.active = true;
    tool.settings.radius = 4.0F;
    tool.settings.density = 50.0F;

    // A press dabs; a short move does not; a move of half the radius does.
    editor::PlantToolFrame frame =
        editor::update_plant_tool(tool, *scene, history, down_at(0.0F, 0.0F), true, true);
    REQUIRE(frame.hover.has_value());
    CHECK(frame.changed);
    const std::size_t first = vegetation_of(*scene, entity).instances.size();
    CHECK(first > 0);
    frame = editor::update_plant_tool(tool, *scene, history, down_at(1.0F, 0.0F), false, true);
    CHECK_FALSE(frame.changed);
    CHECK(vegetation_of(*scene, entity).instances.size() == first);
    frame = editor::update_plant_tool(tool, *scene, history, down_at(6.0F, 0.0F), false, true);
    CHECK(vegetation_of(*scene, entity).instances.size() > first);
    CHECK(history.undo_count() == 0);
    frame = editor::update_plant_tool(tool, *scene, history, down_at(6.0F, 0.0F), false, false);
    CHECK(frame.end.ended);
    CHECK(frame.end.recorded);
    CHECK(frame.end.added == vegetation_of(*scene, entity).instances.size());
    CHECK(history.undo_count() == 1);
    const Vegetation painted = vegetation_of(*scene, entity);
    check_on_surface(*scene, terrain, painted.instances);
    for (const PlantInstance& plant : painted.instances) {
        CHECK(plant.position[0] >= -4.001F);
        CHECK(plant.position[0] <= 10.001F);
    }

    // Erase in a circle around the first dab.
    tool.settings.mode = editor::PlantBrushMode::Erase;
    tool.settings.radius = 3.0F;
    frame = editor::update_plant_tool(tool, *scene, history, down_at(0.0F, 0.0F), true, true);
    CHECK(frame.changed);
    frame = editor::update_plant_tool(tool, *scene, history, std::nullopt, false, false);
    CHECK(frame.end.recorded);
    CHECK(frame.end.removed > 0);
    CHECK(frame.end.added == 0);
    for (const PlantInstance& plant : vegetation_of(*scene, entity).instances) {
        CHECK(std::hypot(plant.position[0], plant.position[2]) > 3.0F);
    }
    REQUIRE(history.undo(*scene, selection));
    CHECK(vegetation_of(*scene, entity) == painted);
    REQUIRE(history.undo(*scene, selection));
    CHECK(vegetation_of(*scene, entity).instances.empty());

    // A miss does not start a stroke; turning the tool off ends one; another scene drops it.
    frame = editor::update_plant_tool(tool, *scene, history, down_at(500.0F, 0.0F), true, true);
    CHECK_FALSE(tool.stroke.has_value());
    tool.settings.mode = editor::PlantBrushMode::Add;
    static_cast<void>(
        editor::update_plant_tool(tool, *scene, history, down_at(0.0F, 0.0F), true, true));
    REQUIRE(tool.stroke.has_value());
    tool.active = false;
    frame = editor::update_plant_tool(tool, *scene, history, down_at(0.0F, 0.0F), false, true);
    CHECK(frame.end.recorded);
    tool.active = true;
    static_cast<void>(
        editor::update_plant_tool(tool, *scene, history, down_at(0.0F, 0.0F), true, true));
    REQUIRE(tool.stroke.has_value());
    scene_io::Scene other;
    frame = editor::update_plant_tool(tool, other, history, std::nullopt, false, true);
    CHECK(frame.end.ended);
    CHECK_FALSE(frame.end.recorded);
    CHECK_FALSE(tool.stroke.has_value());
}

TEST_CASE("terrain height edits re-snap the plants on the same undo step", "[editor][vegetation]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Model model = make_model(scene);
    const Entity entity = make_vegetation(scene, history, model);
    const Entity terrain = make_terrain(scene, history);
    REQUIRE(editor::scatter_by_rules(scene.registry(), history, entity, std::nullopt).ok);
    // A plant off the terrain stays where it is.
    vegetation_of(scene, entity)
        .instances.push_back(PlantInstance{.position = {100.0F, 7.0F, 100.0F}});
    history.clear();
    const Vegetation planted = vegetation_of(scene, entity);
    const world::Terrain flat = scene.registry().get<world::Terrain>(terrain);

    SECTION("Regenerate") {
        scene.registry().get<world::Terrain>(terrain).generator.seed = 77;
        const std::uint64_t pushes = history.pushes();
        REQUIRE(editor::regenerate_terrain(scene.registry(), history, terrain).ok);
        CHECK(editor::resnap_plants(scene.registry(), history, pushes) > 0);
    }
    SECTION("a height scale change") {
        const world::Terrain before = scene.registry().get<world::Terrain>(terrain);
        history.begin_edit<aurore::world::Terrain>(scene.registry(), terrain, before);
        scene.registry().get<world::Terrain>(terrain).height_scale *= 2.0F;
        const std::uint64_t pushes = history.pushes();
        history.end_edit<aurore::world::Terrain>(scene.registry());
        CHECK(editor::resnap_plants(scene.registry(), history, pushes) > 0);
    }
    SECTION("a Raise stroke") {
        editor::TerrainToolState tool;
        tool.active = true;
        tool.settings.radius = 20.0F;
        tool.settings.strength = 1.0F;
        static_cast<void>(editor::update_terrain_tool(tool, scene, history, down_at(0.0F, 0.0F),
                                                      true, true, 0.1F));
        const std::uint64_t pushes = history.pushes();
        const editor::TerrainToolFrame end =
            editor::update_terrain_tool(tool, scene, history, std::nullopt, false, false, 0.1F);
        REQUIRE(end.end.heights_changed());
        CHECK(editor::resnap_plants(scene.registry(), history, pushes) > 0);
    }
    CHECK(history.undo_count() == 1);
    const Vegetation snapped = vegetation_of(scene, entity);
    check_on_surface(
        scene, terrain,
        std::vector<PlantInstance>(snapped.instances.begin(), snapped.instances.end() - 1));
    CHECK(snapped.instances.back() == planted.instances.back());
    const world::Terrain edited = scene.registry().get<world::Terrain>(terrain);

    REQUIRE(history.undo(scene, selection));
    // The surface comes back (the Regenerate section changed the seed outside the history).
    CHECK(scene.registry().get<world::Terrain>(terrain).heights == flat.heights);
    CHECK(scene.registry().get<world::Terrain>(terrain).height_scale == flat.height_scale);
    CHECK(vegetation_of(scene, entity) == planted);
    REQUIRE(history.redo(scene, selection));
    CHECK(scene.registry().get<world::Terrain>(terrain) == edited);
    CHECK(vegetation_of(scene, entity) == snapped);
}

TEST_CASE("a re-snap without a new entry moves the plants but attaches nothing",
          "[editor][vegetation]") {
    scene_io::Scene scene;
    editor::EditHistory history;
    editor::SelectionState selection;
    const Model model = make_model(scene);
    const Entity entity = make_vegetation(scene, history, model);
    static_cast<void>(make_terrain(scene, history));
    vegetation_of(scene, entity)
        .instances.push_back(PlantInstance{.position = {1.0F, 50.0F, 1.0F}});
    // The newest entry is a terrain entry, but the re-snap did not follow it.
    const Entity terrain = world::colliding_terrain(scene.registry()).value();
    scene.registry().get<world::Terrain>(terrain).generator.seed = 9;
    REQUIRE(editor::regenerate_terrain(scene.registry(), history, terrain).ok);
    const std::uint64_t pushes = history.pushes();
    CHECK(editor::resnap_plants(scene.registry(), history, pushes) == 1);
    CHECK(vegetation_of(scene, entity).instances[0].position[1] != 50.0F);
    REQUIRE(history.undo(scene, selection));
    CHECK(vegetation_of(scene, entity).instances[0].position[1] != 50.0F);
}

TEST_CASE("an authored vegetation saves byte-identically and survives Play/Stop",
          "[editor][vegetation]") {
    auto scene = std::make_unique<scene_io::Scene>();
    editor::EditHistory history;
    editor::SelectionState selection;
    const Model model = make_model(*scene);
    const Entity entity = make_vegetation(*scene, history, model);
    static_cast<void>(make_terrain(*scene, history));
    REQUIRE(editor::scatter_by_rules(scene->registry(), history, entity, std::nullopt).ok);
    vegetation_of(*scene, entity).grass.height_max = 0.9F;
    scene->set_wind(world::WindSettings{.velocity = {3.0F, 0.0F, 1.0F}, .gustiness = 0.6F});
    const Vegetation authored = vegetation_of(*scene, entity);

    const TempDir dir("aurore-editor-vegetation-save");
    // Save, load and save again to the same path: the scene and its `.veg` sidecar are unchanged.
    const std::filesystem::path path = dir.root / "authored.json";
    REQUIRE(scene->save(path));
    const auto saved_files = [&] {
        std::vector<std::pair<std::string, std::string>> files;
        for (const auto& file : std::filesystem::directory_iterator(dir.root)) {
            const std::vector<char> bytes = file_bytes(file.path());
            files.emplace_back(file.path().filename().string(),
                               std::string(bytes.begin(), bytes.end()));
        }
        std::ranges::sort(files);
        return files;
    };
    const auto first = saved_files();
    REQUIRE(std::ranges::count_if(
                first, [](const auto& file) { return file.first.ends_with(".veg"); }) == 1);
    scene_io::Scene loaded;
    REQUIRE(loaded.load(path));
    const world::VegetationChoice choice = world::choose_vegetation(loaded.registry());
    REQUIRE(choice.found);
    CHECK(loaded.registry().get<Vegetation>(choice.entity) == authored);
    REQUIRE(loaded.save(path));
    CHECK((saved_files() == first));

    editor::PlaySession session;
    REQUIRE(session.play(scene, selection, no_prepare).status == editor::PlayStartStatus::Started);
    const world::VegetationChoice playing = world::choose_vegetation(scene->registry());
    REQUIRE(playing.found);
    scene->registry().get<Vegetation>(playing.entity).instances.clear();
    REQUIRE(session.stop(scene, selection));
    const world::VegetationChoice restored = world::choose_vegetation(scene->registry());
    REQUIRE(restored.found);
    CHECK(scene->registry().get<Vegetation>(restored.entity) == authored);
}
