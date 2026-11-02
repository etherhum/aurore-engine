#include <aurore/assets/asset_manager.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/scene/scene.hpp>
#include <aurore/scene/world_transform.hpp>
#include <aurore/scene_renderer/scene_logic.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>

#include "../editor/demo_color.hpp"
#include "../editor/scene_draws.hpp"
#include "null_device.hpp"

using aurore::assets::AssetId;
using aurore::assets::AssetManager;
using aurore::assets::MeshAsset;
using aurore::assets::SubMesh;
using aurore::ecs::Entity;
using aurore::ecs::MeshRenderer;
using aurore::ecs::Transform;
using aurore::editor::choose_rendered_view;
using aurore::editor::collect_scene_draws;
using aurore::editor::DemoColor;
using aurore::editor::DrawMaterial;
using aurore::editor::ViewMode;
using aurore::editor::ViewState;
using aurore::rhi::BufferHandle;
using aurore::scene::Scene;
using aurore::scene::WorldTransform;
using aurore::scene_renderer::Draw;
using Catch::Approx;

namespace {

constexpr BufferHandle kPositions{.id = 11};
constexpr BufferHandle kAttributes{.id = 12};
constexpr BufferHandle kIndices{.id = 13};
constexpr DrawMaterial kMaterial{.material_index = 7, .bindless_texture_index = 3};

// A real AssetManager (over a no-op device) holding a whole-buffer mesh and a two-range
// imported-style mesh (sub-meshes at index 0 and 6).
struct World {
    aurore::test::NullDevice device;
    AssetManager assets{device};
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
                       SubMesh{.first_index = 6, .index_count = 9}},
    });
    std::vector<Draw> draws;

    Entity make(const Transform& transform, AssetId mesh, std::uint32_t first_index = 0) {
        const Entity entity = scene.registry().create();
        scene.registry().emplace<Transform>(entity, transform);
        scene.registry().emplace<MeshRenderer>(
            entity, MeshRenderer{.mesh = mesh, .first_index = first_index, .material = nullptr});
        scene.registry().emplace<DemoColor>(entity, DemoColor{.r = 0.25F, .g = 0.5F, .b = 0.75F});
        return entity;
    }
    void collect(ViewMode mode) {
        aurore::scene::propagate_world_transforms(scene.registry());
        collect_scene_draws(scene.registry(), assets, mode, kMaterial, draws);
    }
};

} // namespace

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
                        world.draws);
    CHECK(world.draws.empty());

    static_cast<void>(no_world);
    aurore::scene::propagate_world_transforms(world.scene.registry());
    collect_scene_draws(world.scene.registry(), world.assets, ViewMode::Lit, kMaterial,
                        world.draws);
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
