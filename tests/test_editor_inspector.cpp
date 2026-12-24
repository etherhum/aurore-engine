// 0051:T003: the Inspector itself, driven by a pointer. Wherever it presses and drags, the scene
// changes by at most one undo step, and that step brings the scene back.

#include <aurore/core/jobs/job_system.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <imgui.h>
#include <iterator>
#include <string>

#include "../editor/edit_history.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/inspector_panel.hpp"
#include "../editor/kit/style.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

namespace editor = aurore::editor;
namespace world = aurore::world;
using aurore::ecs::Entity;

namespace {

constexpr float kWidth = 350.0F;
constexpr float kHeight = 1400.0F;
constexpr float kRow = 18.0F; // less than a widget's height: none is missed
constexpr int kRows = 76;

const std::filesystem::path kScenes =
    std::filesystem::path(AURORE_SOURCE_DIR) / "projects/Sandbox/Assets/Scenes";

struct Session {
    aurore::test::TempDir dir{"aurore_inspector_"};
    aurore::test::CountingDevice device;
    aurore::assets::AssetDatabase database;
    aurore::residency::ResidencyManager gpu{device, database, aurore::core::jobs::engine_pool()};
    editor::SceneAssets assets{database, gpu};
    editor::MaterialInspectorContext context{assets};
    editor::TerrainToolState terrain_tool;
    editor::PlantToolState plant_tool;
    aurore::scene_io::Scene scene;
    editor::SelectionState selection;
    editor::EditHistory history;

    Session() {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = ImVec2(800.0F, kHeight);
        io.DeltaTime = 1.0F / 60.0F;
        editor::kit::apply_style();
        context.terrain_tool = &terrain_tool;
        context.plant_tool = &plant_tool;
    }
    ~Session() {
        ImGui::DestroyContext();
    }
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    Session(Session&&) = delete;
    Session& operator=(Session&&) = delete;

    void frame(float x, float y, bool down) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(0, down);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        ImGui::SetNextWindowSize(ImVec2(kWidth, kHeight));
        editor::draw_inspector_panel(scene, selection.selected(scene.registry()),
                                     selection.scene_epoch(), history, context);
        ImGui::Render();
    }
    // Beside the panel: it closes an open list.
    void click_outside() {
        frame(700.0F, 5.0F, false);
        frame(700.0F, 5.0F, true);
        frame(700.0F, 5.0F, false);
    }
    void drag(float x, float y) {
        frame(x, y, false);
        frame(x, y, true);
        frame(x + 8.0F, y, true);
        frame(x + 16.0F, y, true);
        frame(x + 16.0F, y, false);
        click_outside();
    }
    // What the scene file holds. It names the terrain's and the plants' data by their contents.
    std::string saved() {
        const std::filesystem::path path = dir.root / "scene.json";
        REQUIRE(scene.save(path));
        std::ifstream file(path);
        return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    }

    // Presses and drags at every row of the panel. Returns how many of the drags were an edit.
    int drag_over_panel(Entity entity) {
        int edits = 0;
        const std::string before = saved();
        for (const float x : {60.0F, 130.0F, 215.0F}) {
            for (int row = 0; row < kRows; ++row) {
                const float y = 30.0F + (static_cast<float>(row) * kRow);
                CAPTURE(x, y);
                selection.select(scene.registry(), entity);
                const std::uint64_t recorded = history.pushes();
                drag(x, y);
                const std::uint64_t steps = history.pushes() - recorded;
                CHECK(steps <= 1);
                if (steps == 0) {
                    drag(x, y); // opens a section that the first one closed
                    CHECK(history.pushes() == recorded);
                    continue; // the comparison after the next edit's undo covers it
                }
                ++edits;
                CHECK(saved() != before);
                REQUIRE(history.undo(scene, selection));
                REQUIRE(saved() == before);
                click_outside();
            }
        }
        CHECK(saved() == before);
        UNSCOPED_INFO(edits << " edits");
        return edits;
    }
};

template <typename Component> Entity first_with(aurore::scene_io::Scene& scene) {
    for (auto [entity, component] : aurore::ecs::View<Component>(scene.registry())) {
        return entity;
    }
    return aurore::ecs::kNullEntity;
}

} // namespace

TEST_CASE("every drag on an entity in the Inspector is at most one undo step", "[editor][ui]") {
    Session session;
    aurore::ecs::Registry& registry = session.scene.registry();

    SECTION("a light") {
        const Entity entity =
            editor::create_light(session.scene, aurore::ecs::kNullEntity, world::LightType::Point);
        // Transform: nine fields. Light: the colour, the intensity and the range.
        CHECK(session.drag_over_panel(entity) >= 12);
    }
    SECTION("a body with a collider") {
        const Entity entity = editor::create_entity(session.scene, aurore::ecs::kNullEntity);
        registry.emplace<world::RigidBody>(entity);
        registry.emplace<world::Collider>(entity);
        CHECK(session.drag_over_panel(entity) >= 15);
    }
    SECTION("a character and a camera") {
        const Entity entity = editor::create_entity(session.scene, aurore::ecs::kNullEntity);
        registry.emplace<world::CharacterController>(entity);
        registry.emplace<world::Camera>(entity);
        CHECK(session.drag_over_panel(entity) >= 20);
    }
}

TEST_CASE("every drag on the terrain in the Inspector is at most one undo step", "[editor][ui]") {
    Session session;
    REQUIRE(session.scene.load(kScenes / "terrain_scene.json"));
    CHECK(session.drag_over_panel(first_with<world::Terrain>(session.scene)) >= 20);
}

TEST_CASE("every drag on the vegetation in the Inspector is at most one undo step",
          "[editor][ui]") {
    Session session;
    REQUIRE(session.scene.load(kScenes / "vegetation_scene.json"));
    CHECK(session.drag_over_panel(first_with<world::Vegetation>(session.scene)) >= 20);
}
