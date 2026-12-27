// 0038:T003: the editor's vegetation feed - plant types resolved to the renderer's draws, the
// culling radius, and a revision that changes only with the data; 0038:T003b: the grass input from
// the drawn terrain, its revision, its material and its pushers.

#include <aurore/core/asset_id.hpp>
#include <aurore/ecs/registry.hpp>
#include <aurore/residency/mesh_asset.hpp>
#include <aurore/scene_renderer/grass_logic.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/scene_renderer/vegetation_logic.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain_data.hpp>
#include <aurore/world/vegetation_data.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <vector>

#include "../editor/scene_assets.hpp"
#include "../editor/vegetation_feed.hpp"
#include "counting_device.hpp"

using aurore::assets::MeshAsset;
using aurore::assets::MeshBounds;
using aurore::assets::SubMesh;
using aurore::core::AssetId;
using aurore::editor::DrawMaterial;
using aurore::editor::VegetationFeed;
using aurore::editor::ViewMode;
using aurore::rhi::BufferHandle;
using Catch::Approx;
namespace ecs = aurore::ecs;
namespace world = aurore::world;
namespace sr = aurore::scene_renderer;

namespace {

constexpr BufferHandle kPositions{.id = 11};
constexpr BufferHandle kAttributes{.id = 12};
constexpr BufferHandle kIndices{.id = 13};
constexpr DrawMaterial kMaterial{.material_index = 7, .bindless_texture_index = 3};
constexpr DrawMaterial kErrorMaterial{.material_index = 9, .bindless_texture_index = 4};

struct World {
    aurore::test::CountingDevice device;
    aurore::assets::AssetDatabase assets_db;
    aurore::residency::ResidencyManager assets_gpu{device, assets_db,
                                                   aurore::core::jobs::engine_pool()};
    aurore::editor::SceneAssets assets{assets_db, assets_gpu};
    ecs::Registry registry;
    // Two primitives: a 1 m box around the origin at index 0, a 2 m-high one at index 6.
    AssetId plant_mesh = assets.register_procedural_mesh(MeshAsset{
        .vertex_buffer = kPositions,
        .index_buffer = kIndices,
        .index_count = 15,
        .attribute_buffer = kAttributes,
        .sub_meshes = {SubMesh{.first_index = 0,
                               .index_count = 6,
                               .bounds = MeshBounds{.min = {-0.5F, 0.0F, -0.5F},
                                                    .max = {0.5F, 1.0F, 0.5F},
                                                    .valid = true}},
                       SubMesh{.first_index = 6,
                               .index_count = 9,
                               .bounds = MeshBounds{.min = {0.0F, 0.0F, 0.0F},
                                                    .max = {0.0F, 2.0F, 0.0F},
                                                    .valid = true}}},
    });
    VegetationFeed feed;

    world::Vegetation& add_vegetation() {
        const ecs::Entity entity = registry.create();
        return registry.emplace<world::Vegetation>(entity, world::Vegetation{});
    }
    const sr::VegetationInput* update(ViewMode mode = ViewMode::Lit) {
        return feed.update(registry, assets, mode, kMaterial, kErrorMaterial);
    }
};

} // namespace

TEST_CASE("a scene without vegetation feeds none", "[editor][vegetation]") {
    World world;
    CHECK(world.update() == nullptr);
}

TEST_CASE("a plant type's parts become draws of its mesh's primitives, placed by the part",
          "[editor][vegetation]") {
    World world;
    world::Vegetation& vegetation = world.add_vegetation();
    world::PlantType type;
    type.mesh = world.plant_mesh;
    type.draw_distance = 45.0F;
    type.cast_shadows = false;
    world::PlantPart raised;
    raised.first_index = 6;
    raised.position = {0.0F, 1.0F, 0.0F};
    world::PlantPart none; // selects no primitive: left out
    none.first_index = 3;
    world::PlantPart unresolved;
    unresolved.first_index = 0;
    unresolved.material = AssetId::generate();
    type.parts = {raised, none, unresolved};
    vegetation.plant_types.push_back(type);
    vegetation.instances = {world::PlantInstance{
        .plant_type = 0, .position = {1.0F, 2.0F, 3.0F}, .yaw = 0.0F, .scale = 1.0F}};

    const sr::VegetationInput* input = world.update();
    REQUIRE(input != nullptr);
    REQUIRE(input->types.size() == 1);
    REQUIRE(input->draws.size() == 2);
    CHECK(input->types[0].draw_distance == 45.0F);
    CHECK_FALSE(input->types[0].cast_shadows);
    CHECK(input->types[0].first_draw == 0);
    CHECK(input->types[0].draw_count == 2);
    // The raised 2 m primitive reaches 3 m from the plant's origin.
    CHECK(input->types[0].radius == Approx(3.0F));
    CHECK(input->draws[0].first_index == 6);
    CHECK(input->draws[0].index_count == 9);
    CHECK(input->draws[0].part_transform[3][1] == 1.0F);
    CHECK(input->draws[0].half_size == aurore::core::Vec3{0.0F, 1.0F, 0.0F});
    CHECK_FALSE(input->types[0].tree);
    CHECK(input->draws[0].material_index == kMaterial.material_index);
    // An unresolved material draws the error material.
    CHECK(input->draws[1].material_index == kErrorMaterial.material_index);
    CHECK(input->draws[1].position_buffer == kPositions);
    CHECK(input->draws[1].attribute_buffer == kAttributes);
    REQUIRE(input->instances.size() == 1);
    CHECK(input->instances[0].position[2] == 3.0F);
    CHECK(sr::vegetation_input_error(*input).empty());
}

TEST_CASE("a plant type without parts draws every primitive; one without a mesh draws nothing",
          "[editor][vegetation]") {
    World world;
    world::Vegetation& vegetation = world.add_vegetation();
    world::PlantType whole;
    whole.mesh = world.plant_mesh;
    world::PlantType missing;
    missing.mesh = AssetId::generate();
    vegetation.plant_types = {missing, whole};
    const sr::VegetationInput* input = world.update();
    REQUIRE(input != nullptr);
    REQUIRE(input->types.size() == 2);
    CHECK(input->types[0].draw_count == 0);
    CHECK(input->types[1].first_draw == 0);
    CHECK(input->types[1].draw_count == 2);
    CHECK(input->types[1].radius == Approx(2.0F));
}

TEST_CASE("a plant's draws carry the simplified versions of their primitive",
          "[editor][vegetation][versions]") {
    World world;
    const AssetId simplified = world.assets.register_procedural_mesh(MeshAsset{
        .vertex_buffer = kPositions,
        .index_buffer = kIndices,
        .index_count = 15,
        .attribute_buffer = kAttributes,
        .sub_meshes = {SubMesh{.first_index = 0, .index_count = 6},
                       SubMesh{.first_index = 6,
                               .index_count = 9,
                               .bounds = MeshBounds{.min = {-1.0F, 0.0F, 0.0F},
                                                    .max = {1.0F, 4.0F, 0.0F},
                                                    .valid = true}}},
        .versions = {{.sub_mesh = 1, .first_index = 15, .index_count = 6, .error = 0.01F},
                     {.sub_mesh = 1, .first_index = 21, .index_count = 3, .error = 0.05F}},
    });
    world::Vegetation& vegetation = world.add_vegetation();
    world::PlantType type;
    type.mesh = world.plant_mesh;
    vegetation.plant_types.push_back(type);
    const std::uint64_t before = world.update()->revision;

    vegetation.plant_types[0].mesh = simplified;
    vegetation.plant_types[0].parts.resize(2);
    vegetation.plant_types[0].parts[1].first_index = 6;
    vegetation.plant_types[0].parts[1].position = {0.0F, 1.0F, 0.0F};
    vegetation.plant_types[0].parts[1].scale = {2.0F, 2.0F, 2.0F};
    const sr::VegetationInput* input = world.update();
    CHECK(input->revision != before);
    REQUIRE(input->draws.size() == 2);
    CHECK(input->draws[0].version_count == 0);
    const sr::VegetationDrawInput& draw = input->draws[1];
    REQUIRE(draw.version_count == 2);
    CHECK(draw.versions[0] ==
          sr::VegetationVersionInput{.first_index = 15, .index_count = 6, .error = 0.01F});
    CHECK(draw.versions[1].first_index == 21);
    // The sphere of the part's box: scaled by 2 and raised by 1 m.
    CHECK(draw.center.y == Approx(5.0F));
    CHECK(draw.radius == Approx(2.0F * std::sqrt(5.0F)));
    CHECK(sr::vegetation_input_error(*input).empty());
}

TEST_CASE("the vegetation revision changes only when the plants or their draws change",
          "[editor][vegetation]") {
    World world;
    world::Vegetation& vegetation = world.add_vegetation();
    world::PlantType type;
    type.mesh = world.plant_mesh;
    vegetation.plant_types.push_back(type);
    vegetation.instances = {world::PlantInstance{
        .plant_type = 0, .position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F, .scale = 1.0F}};

    const std::uint64_t first = world.update()->revision;
    CHECK(world.update()->revision == first);
    // The view's flags are per frame, not a rebuild.
    const sr::VegetationInput* unlit = world.update(ViewMode::Unlit);
    CHECK(unlit->revision == first);
    CHECK(unlit->instance_flags == sr::kInstanceFlagUnlit);
    CHECK(world.update()->instance_flags == 0U);

    vegetation.instances[0].yaw = 1.0F;
    const std::uint64_t moved = world.update()->revision;
    CHECK(moved != first);
    vegetation.plant_types[0].draw_distance = 10.0F;
    const std::uint64_t retuned = world.update()->revision;
    CHECK(retuned != moved);
    vegetation.plant_types[0].tree = true;
    CHECK(world.update()->types[0].tree);
    CHECK(world.update()->revision == retuned + 1);
}

TEST_CASE("the grass follows the drawn terrain, its revision and the frame's material and pushers",
          "[editor][vegetation][grass]") {
    World world;
    world::Vegetation& vegetation = world.add_vegetation();
    // No terrain: no grass.
    const sr::VegetationInput* bare = world.update();
    REQUIRE(bare != nullptr);
    CHECK(bare->grass == nullptr);

    const ecs::Entity terrain_entity = world.registry.create();
    world.registry.emplace<world::Transform>(terrain_entity,
                                             world::Transform{.position = {1.0F, -3.0F, 2.0F}});
    world::Terrain terrain;
    terrain.sample_count = 65;
    terrain.spacing = 0.5F;
    terrain.height_scale = 10.0F;
    terrain.heights.assign(65 * 65, 1000);
    terrain.weights.assign(65 * 65 * 4, 0);
    world.registry.emplace<world::Terrain>(terrain_entity, terrain);

    const sr::GrassPusher pushers[] = {{.x = 1.0F, .z = 2.0F, .radius = 0.3F, .strength = 1.0F}};
    constexpr DrawMaterial kGrass{.material_index = 5, .bindless_texture_index = 2};
    const auto update = [&] {
        return world.feed.update(
            world.registry, world.assets, ViewMode::Lit, kMaterial, kErrorMaterial, {},
            aurore::editor::GrassFrame{.material = kGrass, .pushers = pushers});
    };
    const sr::VegetationInput* input = update();
    REQUIRE(input != nullptr);
    REQUIRE(input->grass != nullptr);
    const sr::GrassInput& grass = *input->grass;
    CHECK(sr::grass_input_error(grass).empty());
    CHECK(grass.sample_count == 65);
    CHECK(grass.spacing == 0.5F);
    CHECK(grass.height_scale == 10.0F);
    CHECK(grass.translation == aurore::core::Vec3(1.0F, -3.0F, 2.0F));
    CHECK(grass.heights.size() == 65U * 65U);
    CHECK(grass.weights.size() == 65U * 65U * 4U);
    CHECK(grass.layer_density == vegetation.grass.layer_density);
    CHECK(grass.draw_distance == vegetation.grass.draw_distance);
    CHECK(grass.material_index == 5);
    CHECK(grass.bindless_texture_index == 2);
    REQUIRE(grass.pushers.size() == 1);
    CHECK(grass.pushers[0].x == 1.0F);

    // The revision changes with the terrain's data or placement, not every frame.
    const std::uint64_t first = grass.terrain_revision;
    CHECK(update()->grass->terrain_revision == first);
    world.registry.get<world::Terrain>(terrain_entity).weights[1] = 255; // a paint stroke
    const std::uint64_t painted = update()->grass->terrain_revision;
    CHECK(painted != first);
    world.registry.get<world::Terrain>(terrain_entity).heights[3] = 2000; // a sculpt stroke
    const std::uint64_t sculpted = update()->grass->terrain_revision;
    CHECK(sculpted != painted);
    world.registry.get<world::Transform>(terrain_entity).position.y = 0.0F;
    CHECK(update()->grass->terrain_revision != sculpted);
    // A settings change is per frame.
    vegetation.grass.height_max = 0.9F;
    const sr::VegetationInput* retuned = update();
    CHECK(retuned->grass->height_max == 0.9F);

    // Disabled grass feeds none.
    vegetation.grass.enabled = false;
    CHECK(update()->grass == nullptr);
}