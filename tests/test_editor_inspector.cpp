// 0051:T003: the Inspector itself, driven by a pointer. Wherever it presses and drags, the scene
// changes by at most one undo step, and that step brings the scene back. The same for the gizmo.

#include <aurore/core/camera.hpp>
#include <aurore/core/jobs/job_system.hpp>
#include <aurore/ecs/name.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/animator.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/world_transform.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <glm/ext/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_internal.h>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <tuple>

#include "../editor/animation_preview.hpp"
#include "../editor/asset_import.hpp"
#include "../editor/cloud_authoring.hpp"
#include "../editor/edit_history.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/fog_authoring.hpp"
#include "../editor/gizmo.hpp"
#include "../editor/inspector_panel.hpp"
#include "../editor/keys.hpp"
#include "../editor/kit/frame.hpp"
#include "../editor/kit/layout.hpp"
#include "../editor/kit/style.hpp"
#include "../editor/scene_assets.hpp"
#include "../editor/selection_state.hpp"
#include "../editor/sky_authoring.hpp"
#include "../editor/weather_authoring.hpp"
#include "counting_device.hpp"
#include "project_test_support.hpp"

namespace editor = aurore::editor;
namespace world = aurore::world;
using aurore::ecs::Entity;

namespace {

constexpr float kWidth = 375.0F; // of the default layout in a window of 1600 units
constexpr float kHeight = 1400.0F;
constexpr float kRow = 18.0F; // less than a widget's height: none is missed
constexpr int kRows = 76;
constexpr float kSwatch = 185.0F;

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
    editor::EnvironmentStatus environment;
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
        editor::draw_inspector_panel(scene, selection.all(scene.registry()),
                                     selection.scene_epoch(), history, context,
                                     {.catalog = database.catalog(), .environment = environment});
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
        for (const float x : {40.0F, 105.0F, 170.0F}) {
            for (int row = 0; row < kRows; ++row) {
                const float y = 30.0F + (static_cast<float>(row) * kRow);
                CAPTURE(x, y);
                selection.select(scene.registry(), entity);
                const std::uint64_t recorded = history.pushes();
                const std::size_t undoable = history.undo_count();
                drag(x, y);
                const std::uint64_t steps = history.pushes() - recorded;
                CHECK(steps <= 1);
                if (steps == 0) {
                    drag(x, y); // opens a section that the first one closed
                    if (history.undo_count() !=
                        undoable) { // or meets what the first one moved here
                        REQUIRE(history.undo(scene, selection));
                        click_outside();
                    }
                    continue; // the comparison after the next edit's undo covers it
                }
                if (history.undo_count() == undoable) {
                    CHECK(saved() == before); // the drag came back to the value it began with
                    continue;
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

// Opens the picker of every colour that the panel shows and drags in it. Returns how many there
// were.
int drag_in_pickers(Session& session, Entity entity) {
    int pickers = 0;
    const std::string before = session.saved();
    for (int row = 0; row < kRows; ++row) {
        const float y = 30.0F + (static_cast<float>(row) * kRow);
        CAPTURE(y);
        session.selection.select(session.scene.registry(), entity);
        session.click_outside();
        const std::uint64_t recorded = session.history.pushes();
        const std::size_t undoable = session.history.undo_count();
        const auto click = [&] {
            session.frame(kSwatch, y, false);
            session.frame(kSwatch, y, true);
            session.frame(kSwatch, y, false);
            session.frame(kSwatch, y, false);
        };
        click(); // on the swatch, before the labels
        const auto& open = GImGui->OpenPopupStack;
        const ImGuiWindow* const popup = open.empty() ? nullptr : open.back().Window;
        if (popup == nullptr) {
            click(); // opens a section that the first one closed
            session.click_outside();
            while (session.history.undo_count() > undoable) { // a checkbox
                REQUIRE(session.history.undo(session.scene, session.selection));
            }
            continue;
        }
        const ImVec2 at(popup->Pos.x + 60.0F, popup->Pos.y + 60.0F);
        session.frame(at.x, at.y, false);
        session.frame(at.x, at.y, true);
        session.frame(at.x + 20.0F, at.y + 10.0F, true);
        session.frame(at.x + 40.0F, at.y + 20.0F, true);
        session.frame(at.x + 40.0F, at.y + 20.0F, false);
        session.click_outside();
        if (session.history.pushes() == recorded) {
            continue; // a list
        }
        CHECK(session.history.pushes() == recorded + 1);
        CHECK(session.saved() != before);
        REQUIRE(session.history.undo(session.scene, session.selection));
        CHECK(session.saved() == before);
        ++pickers;
    }
    return pickers;
}

template <typename Component> Entity first_with(aurore::scene_io::Scene& scene) {
    const aurore::ecs::View<Component> found(scene.registry());
    return found.begin() == found.end() ? aurore::ecs::kNullEntity : std::get<0>(*found.begin());
}

} // namespace

TEST_CASE("every drag on an entity in the Inspector is at most one undo step", "[editor][ui]") {
    Session session;
    aurore::ecs::Registry& registry = session.scene.registry();

    SECTION("a light") {
        const Entity entity =
            editor::create_light(session.scene, aurore::ecs::kNullEntity, world::LightType::Point);
        // Transform: nine fields. Light: the colour, the intensity, the range and the fog strength.
        CHECK(session.drag_over_panel(entity) >= 13);
    }
    SECTION("a spot") {
        const Entity entity =
            editor::create_light(session.scene, aurore::ecs::kNullEntity, world::LightType::Spot);
        // The two angles too.
        CHECK(session.drag_over_panel(entity) >= 15);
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

TEST_CASE("the Inspector edits a group in one step and leaves the others' values",
          "[editor][ui][group]") {
    Session session;
    aurore::ecs::Registry& registry = session.scene.registry();
    const auto light = [&](world::LightType type, float x, float intensity) {
        const Entity entity = editor::create_light(session.scene, aurore::ecs::kNullEntity, type);
        registry.get<world::Transform>(entity).position = {x, 2.0F * x, 3.0F * x};
        registry.get<world::Light>(entity).intensity = intensity;
        return entity;
    };
    const Entity first = light(world::LightType::Point, 1.0F, 100.0F);
    const Entity plain = editor::create_entity(session.scene, aurore::ecs::kNullEntity);
    const Entity last = light(world::LightType::Point, 2.0F, 200.0F);
    const std::string before = session.saved();
    const world::Transform start = registry.get<world::Transform>(first);
    const float intensity = registry.get<world::Light>(first).intensity;
    int places = 0;
    int lights = 0;
    for (const float x : {40.0F, 105.0F, 170.0F}) {
        for (int row = 0; row < 40; ++row) {
            const float y = 30.0F + (static_cast<float>(row) * kRow);
            CAPTURE(x, y);
            session.selection.select_all(registry, {first, plain, last});
            const std::size_t undoable = session.history.undo_count();
            const world::Transform main = registry.get<world::Transform>(last);
            session.drag(x, y);
            if (session.history.undo_count() == undoable) {
                session.drag(x, y); // opens a section that the first one closed
            }
            if (session.history.undo_count() == undoable) {
                continue;
            }
            REQUIRE(session.history.undo_count() == undoable + 1);
            const world::Transform& one = registry.get<world::Transform>(first);
            const world::Transform& shown = registry.get<world::Transform>(last);
            for (int axis = 0; axis < 3; ++axis) {
                if (shown.position[axis] != main.position[axis]) {
                    ++places;
                    CHECK(one.position[axis] == shown.position[axis]);
                    CHECK(registry.get<world::Transform>(plain).position[axis] ==
                          shown.position[axis]);
                } else {
                    CHECK(one.position[axis] == start.position[axis]);
                }
            }
            if (registry.get<world::Light>(last).intensity != 200.0F) {
                ++lights;
                CHECK(registry.get<world::Light>(first).intensity ==
                      registry.get<world::Light>(last).intensity);
            } else {
                CHECK(registry.get<world::Light>(first).intensity == intensity);
            }
            CHECK_FALSE(registry.has<world::Light>(plain));
            REQUIRE(session.history.undo(session.scene, session.selection));
            REQUIRE(session.saved() == before);
            session.click_outside();
        }
    }
    CHECK(places >= 3);
    CHECK(lights >= 1);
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

TEST_CASE("with nothing selected, every drag on the scene's settings is at most one undo step",
          "[editor][ui]") {
    Session session;
    editor::enable_scene_sky(session.scene, session.history, true);
    editor::enable_scene_clouds(session.scene, session.history, true);
    editor::enable_scene_fog(session.scene, session.history, true);
    // Sky: exposure, haze, ground. Clouds: four values per layer and the density. Fog: eight values
    // and the colour. Wind: velocity, gustiness.
    CHECK(session.drag_over_panel(aurore::ecs::kNullEntity) >= 21);
}

TEST_CASE("every drag on the scene's weather is at most one undo step", "[editor][ui]") {
    Session session;
    editor::enable_scene_weather(session.scene, session.history, true);
    REQUIRE(editor::add_weather_step(session.scene, session.history));
    // Ten values of the clouds, eight of the fog, two of the wind and two of the step.
    CHECK(session.drag_over_panel(aurore::ecs::kNullEntity) >= 22);
}

TEST_CASE("a drag in the picker of a colour is one undo step", "[editor][ui]") {
    Session session;
    SECTION("a light") {
        const Entity entity =
            editor::create_light(session.scene, aurore::ecs::kNullEntity, world::LightType::Point);
        CHECK(drag_in_pickers(session, entity) >= 1);
    }
    SECTION("the ground and the fog") {
        editor::enable_scene_sky(session.scene, session.history, true);
        editor::enable_scene_fog(session.scene, session.history, true);
        CHECK(drag_in_pickers(session, aurore::ecs::kNullEntity) >= 2);
    }
}

TEST_CASE("Rename puts the keyboard in the Name field and Enter records one step", "[editor][ui]") {
    Session session;
    auto& registry = session.scene.registry();
    const Entity entity = registry.create();
    registry.emplace<world::Transform>(entity, world::Transform{});
    registry.emplace<aurore::ecs::Name>(entity, aurore::ecs::Name{"Old"});
    session.selection.select(registry, entity);
    const auto idle = [&session] { session.frame(700.0F, 5.0F, false); };
    const auto press = [&](ImGuiKey key) {
        ImGui::GetIO().AddKeyEvent(key, true);
        idle();
        ImGui::GetIO().AddKeyEvent(key, false);
        idle();
    };
    idle();
    const auto rename = [&](const char* text) {
        editor::edit_entity_name();
        for (int i = 0; i < 3; ++i) {
            idle();
        }
        REQUIRE(ImGui::GetIO().WantTextInput);
        ImGui::GetIO().AddInputCharactersUTF8(text);
        idle();
    };
    rename("New"); // replaces the old name, which was selected
    press(ImGuiKey_Enter);
    CHECK(registry.get<aurore::ecs::Name>(entity).value == "New");
    CHECK(session.history.undo_count() == 1);
    CHECK_FALSE(ImGui::GetIO().WantTextInput);

    rename("Other");
    press(ImGuiKey_Escape);
    CHECK(registry.get<aurore::ecs::Name>(entity).value == "New");
    CHECK(session.history.undo_count() == 1);

    // Asked with nothing selected: forgotten, not kept for the next selection.
    session.selection.clear();
    editor::edit_entity_name();
    idle();
    session.selection.select(registry, entity);
    for (int i = 0; i < 3; ++i) {
        idle();
    }
    CHECK_FALSE(ImGui::GetIO().WantTextInput);
}

TEST_CASE("a drag of the gizmo moves the entity along the handle in one undo step",
          "[editor][ui]") {
    Session session;
    aurore::ecs::Registry& registry = session.scene.registry();
    const Entity entity = editor::create_entity(session.scene, aurore::ecs::kNullEntity);
    registry.emplace<world::WorldTransform>(entity);
    session.selection.select(registry, entity);
    const aurore::core::Camera camera{
        .position = {0.0F, 0.0F, 10.0F}, .target = {0.0F, 0.0F, 0.0F}, .aspect = 1.0F};
    const aurore::core::Mat4 projection = aurore::core::perspective(
        camera.fov_radians, camera.aspect, camera.near_plane, camera.far_plane);
    const std::string before = session.saved();
    constexpr float kMiddle = 300.0F;
    bool owns_pointer = false;
    std::optional<editor::MenuCommand> command;
    const auto frame = [&](float x, float y, bool down) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(0, down);
        editor::kit::begin_frame();
        ImGui::SetNextWindowPos(ImVec2(0.0F, 0.0F));
        ImGui::SetNextWindowSize(ImVec2(2.0F * kMiddle, 2.0F * kMiddle));
        {
            const editor::kit::Scope window = editor::kit::window("View");
            owns_pointer = editor::draw_viewport_gizmo(
                session.scene, std::span(&entity, 1), camera.view(), projection,
                {.min_x = 0.0F, .min_y = 0.0F, .max_x = 2.0F * kMiddle, .max_y = 2.0F * kMiddle},
                {}, session.history);
        }
        command = editor::pressed_command(false);
        editor::kit::end_frame();
        registry.get<world::WorldTransform>(entity).matrix = glm::translate(
            aurore::core::Mat4{1.0F}, registry.get<world::Transform>(entity).position);
    };
    frame(50.0F, 50.0F, false);
    frame(50.0F, 50.0F, false);
    CHECK_FALSE(owns_pointer);

    // On the X axis, right of the centre.
    constexpr float kHandle = kMiddle + 35.0F;
    frame(kHandle, kMiddle, false);
    frame(kHandle, kMiddle, false);
    CHECK(owns_pointer);
    frame(kHandle, kMiddle, true);
    frame(kHandle + 20.0F, kMiddle, true);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_W, true);
    frame(kHandle + 40.0F, kMiddle, true);
    CHECK(session.history.undo_count() == 0);
    CHECK(ImGui::IsKeyPressed(ImGuiKey_W, false));
    CHECK_FALSE(command.has_value()); // no key acts during the drag
    ImGui::GetIO().AddKeyEvent(ImGuiKey_W, false);
    frame(kHandle + 40.0F, kMiddle, false);
    frame(50.0F, 50.0F, false);

    const world::Transform moved = registry.get<world::Transform>(entity);
    CHECK(moved.position.x > 0.1F);
    CHECK(std::abs(moved.position.y) < 0.001F);
    CHECK(std::abs(moved.position.z) < 0.001F);
    CHECK(session.history.undo_count() == 1);
    REQUIRE(session.history.undo(session.scene, session.selection));
    CHECK(session.saved() == before);
}

TEST_CASE("the Animation section scrubs and plays a clip without an undo step",
          "[editor][ui][animation]") {
    Session session;
    editor::AnimationPreview preview;
    session.context.animation_preview = &preview;
    aurore::test::write_project(session.dir.root, "Animation");
    session.database.open_project(aurore::assets::load_project(session.dir.root).value());
    const auto imported =
        editor::import_model(session.assets, session.scene, session.selection, session.history,
                             std::filesystem::path(AURORE_SOURCE_DIR) /
                                 "projects/Sandbox/Assets/Characters/Mannequin/UAL1_Standard.glb");
    REQUIRE(imported.ok);
    const auto model =
        editor::skinned_model(session.scene.registry(), session.assets, imported.root);
    REQUIRE(model.has_value());

    int scrubbed = 0;
    int played = 0;
    for (int row = 0; row < kRows; ++row) {
        const float y = 30.0F + (static_cast<float>(row) * kRow);
        session.selection.select(session.scene.registry(), imported.root);
        preview.follow(session.selection.all(session.scene.registry()),
                       session.selection.scene_epoch(), 0.0);
        preview.hold(*model, "Walk_Loop", 0.25F);
        const std::uint64_t recorded = session.history.pushes();
        const std::size_t undoable = session.history.undo_count();
        session.drag(40.0F, y);
        const editor::AnimationPreview::Shown* const shown = preview.find(imported.root);
        if (shown == nullptr || shown->clip != "Walk_Loop") {
            // another clip or none, chosen in the list
        } else if (shown->playing) {
            ++played;
            CHECK(shown->time == 0.25F); // from where it was held
        } else if (shown->time != 0.25F) {
            ++scrubbed;
        } else {
            if (session.history.pushes() == recorded) {
                session.drag(40.0F, y); // opens a section that the first one closed
            }
            while (session.history.undo_count() > undoable) { // of the transform, above
                REQUIRE(session.history.undo(session.scene, session.selection));
            }
            continue;
        }
        CHECK(session.history.pushes() == recorded);
    }
    CHECK(scrubbed > 0);
    CHECK(played > 0);
}

TEST_CASE("the Inspector chooses the clips of an Animator, one undo step each",
          "[editor][ui][animation]") {
    Session session;
    aurore::test::write_project(session.dir.root, "Animator");
    session.database.open_project(aurore::assets::load_project(session.dir.root).value());
    const auto imported =
        editor::import_model(session.assets, session.scene, session.selection, session.history,
                             std::filesystem::path(AURORE_SOURCE_DIR) /
                                 "projects/Sandbox/Assets/Characters/Mannequin/UAL1_Standard.glb");
    REQUIRE(imported.ok);
    auto& registry = session.scene.registry();
    const auto animator = [&]() -> std::optional<world::Animator> {
        return registry.has<world::Animator>(imported.root)
                   ? std::optional(registry.get<world::Animator>(imported.root))
                   : std::nullopt;
    };
    REQUIRE(animator() == world::Animator{});

    // A press on each row, then on a line of the list that it may open.
    std::array<bool, world::kAnimatorRoles.size()> chosen{};
    bool removed = false;
    for (int row = 0; row < kRows; ++row) {
        const float y = 30.0F + (static_cast<float>(row) * kRow);
        CAPTURE(y);
        session.selection.select(registry, imported.root);
        const std::size_t undoable = session.history.undo_count();
        const auto press = [&](float at) {
            session.frame(40.0F, at, false);
            session.frame(40.0F, at, true);
            session.frame(40.0F, at, false);
        };
        press(y);
        if (!ImGui::GetCurrentContext()->OpenPopupStack.empty()) {
            press(y + 62.0F);
        } else if (session.history.undo_count() == undoable) {
            press(y); // opens a section that the first one closed
        }
        session.click_outside();
        const std::optional<world::Animator> now = animator();
        if (!now.has_value()) {
            removed = true;
        } else if (*now != world::Animator{}) {
            CHECK(session.history.undo_count() == undoable + 1);
            for (std::size_t i = 0; i < chosen.size(); ++i) {
                chosen.at(i) |= !((*now).*world::kAnimatorRoles.at(i).clip).empty();
            }
        }
        while (session.history.undo_count() > undoable) {
            REQUIRE(session.history.undo(session.scene, session.selection));
        }
        CHECK(animator() == world::Animator{});
    }
    CHECK(std::ranges::all_of(chosen, [](bool each) { return each; }));
    CHECK(removed);
}
