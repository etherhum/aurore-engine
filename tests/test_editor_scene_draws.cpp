#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>
#include <aurore/simulation/display_poses.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/world_transform.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>

#include "../editor/demo_color.hpp"
#include "../editor/display_world.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/scene_draws.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

using aurore::assets::MeshAsset;
using aurore::assets::SubMesh;
using aurore::core::AssetId;
using aurore::ecs::Entity;
using aurore::editor::choose_rendered_view;
using aurore::editor::collect_scene_draws;
using aurore::editor::DemoColor;
using aurore::editor::DrawMaterial;
using aurore::editor::SceneAssets;
using aurore::editor::ViewMode;
using aurore::editor::ViewState;
using aurore::rhi::BufferHandle;
using aurore::scene_io::Scene;
using aurore::scene_renderer::Draw;
using aurore::world::MaterialRef;
using aurore::world::MeshRenderer;
using aurore::world::Transform;
using aurore::world::WorldTransform;
using Catch::Approx;

namespace {

constexpr BufferHandle kPositions{.id = 11};
constexpr BufferHandle kAttributes{.id = 12};
constexpr BufferHandle kIndices{.id = 13};
constexpr DrawMaterial kMaterial{.material_index = 7, .bindless_texture_index = 3};
constexpr DrawMaterial kErrorMaterial{.material_index = 9, .bindless_texture_index = 4};

// A real SceneAssets (over a counting device that hands out distinct material slots) holding a
// whole-buffer mesh and a two-range imported-style mesh (sub-meshes at index 0 and 6).
struct World {
    aurore::test::CountingDevice device;
    aurore::assets::AssetDatabase assets_db;
    aurore::residency::ResidencyManager assets_gpu{device, assets_db,
                                                   aurore::core::jobs::engine_pool()};
    SceneAssets assets{assets_db, assets_gpu};
    Scene scene;
    AssetId whole = assets.register_procedural_mesh(MeshAsset{
        .vertex_buffer = kPositions,
        .index_buffer = kIndices,
        .index_count = 36,
        .attribute_buffer = kAttributes,
    });
    AssetId ranged = assets.register_procedural_mesh(MeshAsset{
        .vertex_buffer = kPositions,
        .index_buffer = kIndices,
        .index_count = 15,
        .attribute_buffer = kAttributes,
        .sub_meshes = {SubMesh{.first_index = 0, .index_count = 6},
                       SubMesh{.first_index = 6,
                               .index_count = 9,
                               .bounds = {.min = {-1.0F, -2.0F, -3.0F},
                                          .max = {1.0F, 2.0F, 3.0F},
                                          .valid = true}}},
    });
    std::vector<Draw> draws;

    Entity make(const Transform& transform, AssetId mesh, std::uint32_t first_index = 0) {
        const Entity entity = scene.registry().create();
        scene.registry().emplace<Transform>(entity, transform);
        scene.registry().emplace<MeshRenderer>(
            entity, MeshRenderer{.mesh = mesh, .first_index = first_index});
        scene.registry().emplace<DemoColor>(entity, DemoColor{.r = 0.25F, .g = 0.5F, .b = 0.75F});
        return entity;
    }
    void collect(ViewMode mode) {
        aurore::world::propagate_world_transforms(scene.registry());
        collect_scene_draws(scene.registry(), assets, mode, kMaterial, kErrorMaterial, draws);
    }
};

} // namespace

TEST_CASE("collect_scene_draws carries the drawn range's bounds", "[editor][draws]") {
    World world;
    world.make(Transform{}, world.ranged, 0);
    world.make(Transform{}, world.ranged, 6);
    world.collect(ViewMode::Lit);
    REQUIRE(world.draws.size() == 2);
    CHECK_FALSE(world.draws[0].bounds.valid); // never measured: never culled
    CHECK(world.draws[1].bounds.valid);
    CHECK(world.draws[1].bounds.min == aurore::core::Vec3{-1.0F, -2.0F, -3.0F});
    CHECK(world.draws[1].bounds.max == aurore::core::Vec3{1.0F, 2.0F, 3.0F});
}

TEST_CASE("collect_scene_draws turns a mesh entity into one draw with its world matrix",
          "[editor][draws]") {
    World world;
    const Entity entity = world.make(Transform{.position = {1.0F, 2.0F, 3.0F}}, world.whole);

    world.collect(ViewMode::Lit);

    REQUIRE(world.draws.size() == 1);
    const Draw& draw = world.draws[0];
    CHECK(draw.position_buffer == kPositions);
    CHECK(draw.attribute_buffer == kAttributes);
    CHECK(draw.index_buffer == kIndices);
    CHECK(draw.first_index == 0);
    CHECK(draw.index_count == 36);
    CHECK(draw.model[3][0] == Approx(1.0F));
    CHECK(draw.model[3][1] == Approx(2.0F));
    CHECK(draw.model[3][2] == Approx(3.0F));
    CHECK(draw.color[0] == Approx(0.25F));
    CHECK(draw.color[1] == Approx(0.5F));
    CHECK(draw.color[2] == Approx(0.75F));
    CHECK(draw.color[3] == Approx(1.0F));
    CHECK(draw.entity_index == entity.index);
    CHECK(draw.entity_generation == entity.generation);
    CHECK(draw.material_index == 7);
    CHECK(draw.bindless_texture_index == 3);
}

TEST_CASE("the Viewport view marks draws unlit and the Renderer view does not", "[editor][draws]") {
    World world;
    world.make(Transform{}, world.whole);

    world.collect(ViewMode::Unlit);
    REQUIRE(world.draws.size() == 1);
    CHECK((world.draws[0].flags & aurore::scene_renderer::kInstanceFlagUnlit) != 0U);

    world.collect(ViewMode::Lit);
    REQUIRE(world.draws.size() == 1);
    CHECK((world.draws[0].flags & aurore::scene_renderer::kInstanceFlagUnlit) == 0U);
}

TEST_CASE("only the Renderer view casts the sun's shadows, and only while the sun casts them",
          "[editor][draws]") {
    CHECK(aurore::editor::shadows_for_view(ViewMode::Lit, true));
    CHECK_FALSE(aurore::editor::shadows_for_view(ViewMode::Lit, false));
    CHECK_FALSE(aurore::editor::shadows_for_view(ViewMode::Unlit, true));
    CHECK_FALSE(aurore::editor::shadows_for_view(ViewMode::Unlit, false));
}

TEST_CASE("only the Renderer view draws the environment background, and only when the scene asks",
          "[editor][draws]") {
    CHECK(aurore::editor::background_for_view(ViewMode::Lit, true));
    CHECK_FALSE(aurore::editor::background_for_view(ViewMode::Lit, false));
    CHECK_FALSE(aurore::editor::background_for_view(ViewMode::Unlit, true));
    CHECK_FALSE(aurore::editor::background_for_view(ViewMode::Unlit, false));
}

TEST_CASE("collect_scene_draws replaces the previous contents", "[editor][draws]") {
    World world;
    world.make(Transform{}, world.whole);
    world.collect(ViewMode::Lit);
    world.collect(ViewMode::Lit);
    CHECK(world.draws.size() == 1);
}

TEST_CASE("an imported mesh draws the sub-mesh range its reference selects", "[editor][draws]") {
    World world;
    world.make(Transform{}, world.ranged, 6);

    world.collect(ViewMode::Lit);

    REQUIRE(world.draws.size() == 1);
    CHECK(world.draws[0].first_index == 6);
    CHECK(world.draws[0].index_count == 9);
}

TEST_CASE("a reference that selects no sub-mesh draws nothing", "[editor][draws]") {
    World world;
    world.make(Transform{}, world.ranged, 3);
    world.collect(ViewMode::Lit);
    CHECK(world.draws.empty());
}

TEST_CASE("an unresolved mesh reference draws nothing and keeps the others", "[editor][draws]") {
    World world;
    const AssetId missing = AssetId::from_string("11111111-2222-4333-8444-555555555555");
    world.make(Transform{}, missing);
    const Entity drawn = world.make(Transform{}, world.whole);

    world.collect(ViewMode::Lit);

    REQUIRE(world.draws.size() == 1);
    CHECK(world.draws[0].entity_index == drawn.index);
}

TEST_CASE("entities without a color, mesh or world transform are not drawn", "[editor][draws]") {
    World world;
    const Entity no_color = world.make(Transform{}, world.whole);
    world.scene.registry().remove<DemoColor>(no_color);
    const Entity no_mesh = world.scene.registry().create();
    world.scene.registry().emplace<Transform>(no_mesh, Transform{});
    world.scene.registry().emplace<DemoColor>(no_mesh, DemoColor{});
    // Not propagated: has no WorldTransform yet.
    const Entity no_world = world.make(Transform{}, world.whole);

    collect_scene_draws(world.scene.registry(), world.assets, ViewMode::Lit, kMaterial,
                        kErrorMaterial, world.draws);
    CHECK(world.draws.empty());

    static_cast<void>(no_world);
    aurore::world::propagate_world_transforms(world.scene.registry());
    collect_scene_draws(world.scene.registry(), world.assets, ViewMode::Lit, kMaterial,
                        kErrorMaterial, world.draws);
    REQUIRE(world.draws.size() == 1);
    CHECK(world.draws[0].entity_index == no_world.index);
}

TEST_CASE("a mirrored entity keeps its negative determinant for the renderer's winding choice",
          "[editor][draws]") {
    World world;
    world.make(Transform{.scale = {-1.0F, 1.0F, 1.0F}}, world.whole);

    world.collect(ViewMode::Lit);

    REQUIRE(world.draws.size() == 1);
    CHECK(aurore::scene_renderer::winding_variant(world.draws[0].model) ==
          aurore::scene_renderer::WindingVariant::Clockwise);
}

TEST_CASE("choose_rendered_view renders nothing when no view is visible", "[editor][views]") {
    const std::array<ViewState, 2> views{};
    CHECK_FALSE(choose_rendered_view(views, std::nullopt).has_value());
    CHECK_FALSE(choose_rendered_view(views, ViewMode::Lit).has_value());
}

TEST_CASE("choose_rendered_view never picks a hidden view", "[editor][views]") {
    // Index 0 = Viewport (Unlit), 1 = Renderer (Lit).
    std::array<ViewState, 2> views{};
    views[1] = {.visible = true, .hovered = false};
    CHECK(choose_rendered_view(views, ViewMode::Unlit) == ViewMode::Lit);

    views[0] = {.visible = true, .hovered = false};
    views[1] = {.visible = false, .hovered = true}; // a hidden view cannot be hovered/chosen
    CHECK(choose_rendered_view(views, ViewMode::Lit) == ViewMode::Unlit);
}

TEST_CASE("choose_rendered_view prefers the hovered view, then the previous one",
          "[editor][views]") {
    std::array<ViewState, 2> views{};
    views[0] = {.visible = true, .hovered = false};
    views[1] = {.visible = true, .hovered = false};

    CHECK(choose_rendered_view(views, ViewMode::Lit) == ViewMode::Lit);
    CHECK(choose_rendered_view(views, ViewMode::Unlit) == ViewMode::Unlit);
    CHECK(choose_rendered_view(views, std::nullopt) == ViewMode::Unlit);

    views[1].hovered = true;
    CHECK(choose_rendered_view(views, ViewMode::Unlit) == ViewMode::Lit);
}

namespace {

// A project holding one material file, so a MaterialRef can be resident (resolved) or not.
struct MaterialWorld : World {
    aurore::test::TempDir project_dir{"aurore_scene_draws_"};
    AssetId material = AssetId::generate();
    AssetId missing = AssetId::from_string("11111111-2222-4333-8444-555555555555");

    MaterialWorld() {
        aurore::test::write_project(project_dir.root, "Draws");
        const std::filesystem::path file =
            project_dir.root / "Assets" / "Materials" / "m.material.json";
        std::filesystem::create_directories(file.parent_path());
        aurore::assets::write_material_file(file, aurore::assets::MaterialAsset{});
        aurore::test::write_sidecar(file, material, aurore::assets::AssetKind::Material);
        assets.database.open_project(aurore::assets::load_project(project_dir.root).value());
    }

    void reference(Entity entity, AssetId id) {
        scene.registry().emplace<MaterialRef>(entity, MaterialRef{.material = id});
    }
};

} // namespace

TEST_CASE("a resolved MaterialRef draws that material with a white instance colour",
          "[editor][draws][material]") {
    MaterialWorld world;
    REQUIRE(world.assets.resolve_material(world.material).ok());
    const Entity entity = world.make(Transform{}, world.whole);
    world.reference(entity, world.material);

    world.collect(ViewMode::Lit);

    REQUIRE(world.draws.size() == 1);
    const std::uint32_t slot =
        world.assets.find_material(world.material)->instance.material_index();
    CHECK(world.draws[0].material_index == slot);
    CHECK(world.draws[0].material_index != kMaterial.material_index);
    // The material owns the colour: the entity's DemoColor does not tint it.
    for (const float channel : world.draws[0].color) {
        CHECK(channel == Approx(1.0F));
    }
    // The base-colour fallback texture stays the editor's white one.
    CHECK(world.draws[0].bindless_texture_index == kMaterial.bindless_texture_index);
    // DemoColor itself is untouched (never serialized, still required by the draw view).
    CHECK(world.scene.registry().get<DemoColor>(entity).b == Approx(0.75F));
}

TEST_CASE("an unresolved MaterialRef draws the error material and keeps the entity visible",
          "[editor][draws][material]") {
    MaterialWorld world;
    const Entity unresolved = world.make(Transform{}, world.whole);
    world.reference(unresolved, world.missing);
    // A resolvable id that was never made resident is unresolved for the draw path too: the draw
    // path never resolves.
    const Entity not_resident = world.make(Transform{}, world.whole);
    world.reference(not_resident, world.material);

    world.collect(ViewMode::Lit);

    REQUIRE(world.draws.size() == 2);
    for (const Draw& draw : world.draws) {
        CHECK(draw.material_index == kErrorMaterial.material_index);
        CHECK(draw.bindless_texture_index == kErrorMaterial.bindless_texture_index);
        CHECK(draw.color[0] == Approx(1.0F));
        CHECK(draw.color[1] == Approx(1.0F));
        CHECK(draw.color[2] == Approx(1.0F));
    }
    // The reference is kept, so a save loses nothing.
    CHECK(world.scene.registry().get<MaterialRef>(unresolved).material == world.missing);
    CHECK(world.scene.registry().get<MaterialRef>(not_resident).material == world.material);
}

TEST_CASE("entities without a usable MaterialRef draw the default material tinted by DemoColor",
          "[editor][draws][material]") {
    MaterialWorld world;
    REQUIRE(world.assets.resolve_material(world.material).ok());
    const Entity plain = world.make(Transform{}, world.whole);
    const Entity null_ref = world.make(Transform{}, world.whole);
    world.reference(null_ref, AssetId::null());
    const Entity resolved = world.make(Transform{}, world.whole);
    world.reference(resolved, world.material);

    world.collect(ViewMode::Lit);

    REQUIRE(world.draws.size() == 3);
    for (const Draw& draw : world.draws) {
        if (draw.entity_index == resolved.index) {
            CHECK(draw.material_index != kMaterial.material_index);
            CHECK(draw.color[0] == Approx(1.0F));
            continue;
        }
        REQUIRE((draw.entity_index == plain.index || draw.entity_index == null_ref.index));
        CHECK(draw.material_index == kMaterial.material_index);
        CHECK(draw.bindless_texture_index == kMaterial.bindless_texture_index);
        CHECK(draw.color[0] == Approx(0.25F));
        CHECK(draw.color[2] == Approx(0.75F));
    }
}

TEST_CASE("the Viewport view chooses the same material per entity", "[editor][draws][material]") {
    MaterialWorld world;
    REQUIRE(world.assets.resolve_material(world.material).ok());
    const Entity entity = world.make(Transform{}, world.whole);
    world.reference(entity, world.material);

    world.collect(ViewMode::Lit);
    const std::uint32_t lit_slot = world.draws.at(0).material_index;
    world.collect(ViewMode::Unlit);

    REQUIRE(world.draws.size() == 1);
    CHECK(world.draws[0].material_index == lit_slot);
    CHECK((world.draws[0].flags & aurore::scene_renderer::kInstanceFlagUnlit) != 0U);
}

TEST_CASE("collect_scene_draws draws Play's moved roots at their display matrices",
          "[editor][draws][play][display]") {
    World world;
    const Entity moved = world.make(Transform{.position = {0.0F, 2.0F, 0.0F}}, world.whole);
    const Entity still = world.make(Transform{.position = {5.0F, 0.0F, 0.0F}}, world.whole);
    auto& registry = world.scene.registry();

    // Two ticks of a runtime-only record that moves `moved` (as the Play character) down 1 m.
    aurore::simulation::DisplayPoses poses;
    for (int tick = 0; tick < 2; ++tick) {
        poses.before_tick(registry, moved, nullptr);
        registry.get<Transform>(moved).position.y -= 1.0F;
        poses.after_tick(registry, moved, nullptr);
    }
    aurore::world::propagate_world_transforms(registry);
    aurore::editor::DisplayWorld display;
    display.rebuild(registry, poses, 0.5F);
    REQUIRE(display.size() == 1);

    collect_scene_draws(registry, world.assets, ViewMode::Lit, kMaterial, kErrorMaterial,
                        world.draws, &display);
    REQUIRE(world.draws.size() == 2);
    for (const Draw& draw : world.draws) {
        const Entity entity{.index = draw.entity_index, .generation = draw.entity_generation};
        if (entity == moved) {
            CHECK(draw.model == *display.find(moved));
            CHECK(draw.model[3].y == Approx(0.5F)); // halfway between y = 1 and y = 0
            CHECK(registry.get<WorldTransform>(moved).matrix[3].y == Approx(0.0F));
        } else {
            CHECK(entity == still);
            CHECK(draw.model == registry.get<WorldTransform>(still).matrix);
        }
    }

    // Without display matrices every draw uses its WorldTransform (the tick state).
    world.collect(ViewMode::Lit);
    for (const Draw& draw : world.draws) {
        const Entity entity{.index = draw.entity_index, .generation = draw.entity_generation};
        CHECK(draw.model == registry.get<WorldTransform>(entity).matrix);
    }
}
