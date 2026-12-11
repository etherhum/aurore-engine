#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene/hierarchy_components.hpp>
#include <aurore/scene/scene.hpp>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../editor/edit_history.hpp"
#include "../editor/entity_ops.hpp"
#include "../editor/menu_bar.hpp"
#include "../editor/play_session.hpp"
#include "../editor/selection_state.hpp"

using aurore::ecs::Entity;
using aurore::ecs::kNullEntity;
using aurore::ecs::Transform;
using aurore::editor::command_enabled;
using aurore::editor::EditHistory;
using aurore::editor::editor_mode;
using aurore::editor::editor_mode_label;
using aurore::editor::EditorMode;
using aurore::editor::escape_command;
using aurore::editor::execute_menu_command;
using aurore::editor::MenuCommand;
using aurore::editor::MenuOperations;
using aurore::editor::MenuState;
using aurore::editor::play_toggle_command;
using aurore::editor::PlaySession;
using aurore::editor::SelectionState;
using aurore::scene::Scene;

namespace {

constexpr std::array<MenuCommand, 21> kAllCommands = {
    MenuCommand::ImportMesh,
    MenuCommand::ImportEnvironment,
    MenuCommand::LoadScene,
    MenuCommand::SaveScene,
    MenuCommand::SaveSceneAs,
    MenuCommand::Quit,
    MenuCommand::Undo,
    MenuCommand::Redo,
    MenuCommand::Duplicate,
    MenuCommand::FrameSelected,
    MenuCommand::CreateEmptyEntity,
    MenuCommand::CreateDirectionalLight,
    MenuCommand::CreatePointLight,
    MenuCommand::CreateTerrain,
    MenuCommand::CreateVegetation,
    MenuCommand::ToggleAssetsPanel,
    MenuCommand::ToggleShowAllColliders,
    MenuCommand::Play,
    MenuCommand::Pause,
    MenuCommand::Step,
    MenuCommand::Stop,
};

// Records which operation ran (and with which path) so a command is proven to reach exactly its
// own operation and nothing else.
struct Recorder {
    std::vector<std::string> calls;
    std::optional<std::filesystem::path> mesh_choice;
    std::optional<std::filesystem::path> environment_choice;
    std::optional<std::filesystem::path> open_choice;
    std::optional<std::filesystem::path> save_choice;
    std::filesystem::path current = "current.json";

    MenuOperations ops() {
        return MenuOperations{
            .choose_mesh_to_import =
                [this] {
                    calls.emplace_back("choose_mesh");
                    return mesh_choice;
                },
            .import_mesh =
                [this](const std::filesystem::path& p) { calls.push_back("import:" + p.string()); },
            .choose_environment_to_import =
                [this] {
                    calls.emplace_back("choose_environment");
                    return environment_choice;
                },
            .import_environment =
                [this](const std::filesystem::path& p) {
                    calls.push_back("import_environment:" + p.string());
                },
            .choose_scene_to_open =
                [this] {
                    calls.emplace_back("choose_open");
                    return open_choice;
                },
            .choose_scene_to_save =
                [this] {
                    calls.emplace_back("choose_save");
                    return save_choice;
                },
            .current_scene_path = [this] { return current; },
            .load_scene =
                [this](const std::filesystem::path& p) { calls.push_back("load:" + p.string()); },
            .save_scene =
                [this](const std::filesystem::path& p) { calls.push_back("save:" + p.string()); },
            .quit = [this] { calls.emplace_back("quit"); },
            .undo = [this] { calls.emplace_back("undo"); },
            .redo = [this] { calls.emplace_back("redo"); },
            .duplicate = [this] { calls.emplace_back("duplicate"); },
            .frame_selected = [this] { calls.emplace_back("frame"); },
            .create_empty_entity = [this] { calls.emplace_back("create_empty"); },
            .create_directional_light = [this] { calls.emplace_back("create_directional"); },
            .create_point_light = [this] { calls.emplace_back("create_point"); },
            .create_terrain = [this] { calls.emplace_back("create_terrain"); },
            .create_vegetation = [this] { calls.emplace_back("create_vegetation"); },
            .toggle_assets_panel = [this] { calls.emplace_back("toggle_assets"); },
            .toggle_show_all_colliders = [this] { calls.emplace_back("toggle_colliders"); },
            .play = [this] { calls.emplace_back("play"); },
            .pause = [this] { calls.emplace_back("pause"); },
            .step = [this] { calls.emplace_back("step"); },
            .stop = [this] { calls.emplace_back("stop"); },
        };
    }
};

MenuState everything_available() {
    return MenuState{
        .can_undo = true, .can_redo = true, .has_selection = true, .gizmo_active = false};
}

} // namespace

TEST_CASE("Each command is enabled only when its operation can do something", "[editor][menu]") {
    const MenuState none{};
    CHECK(command_enabled(MenuCommand::Quit, none));
    CHECK(command_enabled(MenuCommand::ImportEnvironment, none));
    CHECK(command_enabled(MenuCommand::LoadScene, none));
    CHECK(command_enabled(MenuCommand::SaveScene, none));
    CHECK(command_enabled(MenuCommand::SaveSceneAs, none));
    CHECK_FALSE(command_enabled(MenuCommand::Undo, none));
    CHECK_FALSE(command_enabled(MenuCommand::Redo, none));
    CHECK_FALSE(command_enabled(MenuCommand::Duplicate, none));
    CHECK_FALSE(command_enabled(MenuCommand::FrameSelected, none));

    CHECK(command_enabled(MenuCommand::Undo, MenuState{.can_undo = true}));
    CHECK_FALSE(command_enabled(MenuCommand::Redo, MenuState{.can_undo = true}));
    CHECK(command_enabled(MenuCommand::Redo, MenuState{.can_redo = true}));
    CHECK(command_enabled(MenuCommand::Duplicate, MenuState{.has_selection = true}));
    CHECK(command_enabled(MenuCommand::FrameSelected, MenuState{.has_selection = true}));
}

TEST_CASE("An active gizmo interaction disables everything except Quit", "[editor][menu]") {
    MenuState state = everything_available();
    state.gizmo_active = true;
    for (const MenuCommand command : kAllCommands) {
        CHECK(command_enabled(command, state) == (command == MenuCommand::Quit));
    }
}

TEST_CASE("Each enabled command runs exactly its own operation", "[editor][menu]") {
    const MenuState state = everything_available();
    const auto run = [&](MenuCommand command, Recorder& recorder) {
        const MenuOperations ops = recorder.ops();
        return execute_menu_command(command, state, ops);
    };

    SECTION("Quit, Undo, Redo, Duplicate, Frame Selected and the Create commands") {
        const std::array<std::pair<MenuCommand, const char*>, 12> cases = {{
            {MenuCommand::Quit, "quit"},
            {MenuCommand::Undo, "undo"},
            {MenuCommand::Redo, "redo"},
            {MenuCommand::Duplicate, "duplicate"},
            {MenuCommand::FrameSelected, "frame"},
            {MenuCommand::CreateEmptyEntity, "create_empty"},
            {MenuCommand::CreateDirectionalLight, "create_directional"},
            {MenuCommand::CreatePointLight, "create_point"},
            {MenuCommand::CreateTerrain, "create_terrain"},
            {MenuCommand::CreateVegetation, "create_vegetation"},
            {MenuCommand::ToggleAssetsPanel, "toggle_assets"},
            {MenuCommand::ToggleShowAllColliders, "toggle_colliders"},
        }};
        for (const auto& [command, expected] : cases) {
            Recorder recorder;
            CHECK(run(command, recorder));
            CHECK(recorder.calls == std::vector<std::string>{expected});
        }
    }
    SECTION("Save Scene saves the current path without asking") {
        Recorder recorder;
        recorder.current = "scenes/now.json";
        CHECK(run(MenuCommand::SaveScene, recorder));
        CHECK(recorder.calls == std::vector<std::string>{"save:scenes/now.json"});
    }
    SECTION("Load Scene loads what the open dialog returned") {
        Recorder recorder;
        recorder.open_choice = std::filesystem::path("other/level.json");
        CHECK(run(MenuCommand::LoadScene, recorder));
        CHECK(recorder.calls == std::vector<std::string>{"choose_open", "load:other/level.json"});
    }
    SECTION("Save Scene As saves to what the save dialog returned") {
        Recorder recorder;
        recorder.save_choice = std::filesystem::path("copy/level.json");
        CHECK(run(MenuCommand::SaveSceneAs, recorder));
        CHECK(recorder.calls == std::vector<std::string>{"choose_save", "save:copy/level.json"});
    }
    SECTION("Import Mesh imports what the open dialog returned") {
        Recorder recorder;
        recorder.mesh_choice = std::filesystem::path("models/rock.glb");
        CHECK(run(MenuCommand::ImportMesh, recorder));
        CHECK(recorder.calls == std::vector<std::string>{"choose_mesh", "import:models/rock.glb"});
    }
    SECTION("Import Environment imports what the open dialog returned") {
        Recorder recorder;
        recorder.environment_choice = std::filesystem::path("skies/dawn.hdr");
        CHECK(run(MenuCommand::ImportEnvironment, recorder));
        CHECK(recorder.calls ==
              std::vector<std::string>{"choose_environment", "import_environment:skies/dawn.hdr"});
    }
}

TEST_CASE("A cancelled dialog does nothing", "[editor][menu]") {
    const MenuState state = everything_available();

    Recorder open_cancelled;
    const MenuOperations open_ops = open_cancelled.ops();
    CHECK_FALSE(execute_menu_command(MenuCommand::LoadScene, state, open_ops));
    CHECK(open_cancelled.calls == std::vector<std::string>{"choose_open"});

    Recorder save_cancelled;
    const MenuOperations save_ops = save_cancelled.ops();
    CHECK_FALSE(execute_menu_command(MenuCommand::SaveSceneAs, state, save_ops));
    CHECK(save_cancelled.calls == std::vector<std::string>{"choose_save"});

    Recorder mesh_cancelled;
    const MenuOperations mesh_ops = mesh_cancelled.ops();
    CHECK_FALSE(execute_menu_command(MenuCommand::ImportMesh, state, mesh_ops));
    CHECK(mesh_cancelled.calls == std::vector<std::string>{"choose_mesh"});

    Recorder environment_cancelled;
    const MenuOperations environment_ops = environment_cancelled.ops();
    CHECK_FALSE(execute_menu_command(MenuCommand::ImportEnvironment, state, environment_ops));
    CHECK(environment_cancelled.calls == std::vector<std::string>{"choose_environment"});
}

TEST_CASE("A disabled command runs nothing, not even a dialog", "[editor][menu]") {
    SECTION("nothing to undo, redo, duplicate or frame") {
        const MenuState state{};
        for (const MenuCommand command : {MenuCommand::Undo, MenuCommand::Redo,
                                          MenuCommand::Duplicate, MenuCommand::FrameSelected}) {
            Recorder recorder;
            const MenuOperations ops = recorder.ops();
            CHECK_FALSE(execute_menu_command(command, state, ops));
            CHECK(recorder.calls.empty());
        }
    }
    SECTION("a gizmo interaction blocks scene commands and their dialogs") {
        MenuState state = everything_available();
        state.gizmo_active = true;
        for (const MenuCommand command : kAllCommands) {
            if (command == MenuCommand::Quit) {
                continue;
            }
            Recorder recorder;
            recorder.mesh_choice = std::filesystem::path("m.glb");
            recorder.environment_choice = std::filesystem::path("e.hdr");
            recorder.open_choice = std::filesystem::path("a.json");
            recorder.save_choice = std::filesystem::path("b.json");
            const MenuOperations ops = recorder.ops();
            CHECK_FALSE(execute_menu_command(command, state, ops));
            CHECK(recorder.calls.empty());
        }
    }
    SECTION("Quit still closes during a gizmo interaction") {
        MenuState state = everything_available();
        state.gizmo_active = true;
        Recorder recorder;
        const MenuOperations ops = recorder.ops();
        CHECK(execute_menu_command(MenuCommand::Quit, state, ops));
        CHECK(recorder.calls == std::vector<std::string>{"quit"});
    }
}

TEST_CASE("Menu commands drive the real history, duplicate and selection", "[editor][menu]") {
    Scene scene;
    SelectionState selection;
    EditHistory history;

    const auto entity_count = [&] {
        std::size_t count = 0;
        for (auto [entity, transform] : aurore::ecs::View<Transform>(scene.registry())) {
            static_cast<void>(entity);
            static_cast<void>(transform);
            ++count;
        }
        return count;
    };
    const auto state = [&] {
        return MenuState{.can_undo = history.can_undo(),
                         .can_redo = history.can_redo(),
                         .has_selection = selection.selected(scene.registry()) != kNullEntity,
                         .gizmo_active = false};
    };
    MenuOperations ops;
    ops.undo = [&] { static_cast<void>(history.undo(scene, selection)); };
    ops.redo = [&] { static_cast<void>(history.redo(scene, selection)); };
    ops.duplicate = [&] {
        static_cast<void>(
            history.duplicate(scene, selection, selection.selected(scene.registry())));
    };

    // Nothing selected, nothing recorded: every Edit command is refused.
    CHECK_FALSE(execute_menu_command(MenuCommand::Undo, state(), ops));
    CHECK_FALSE(execute_menu_command(MenuCommand::Duplicate, state(), ops));

    const Entity created = history.create(scene, selection, kNullEntity);
    REQUIRE(created != kNullEntity);
    CHECK(entity_count() == 1);

    CHECK(execute_menu_command(MenuCommand::Duplicate, state(), ops));
    CHECK(entity_count() == 2);

    CHECK(execute_menu_command(MenuCommand::Undo, state(), ops)); // removes the copy
    CHECK(entity_count() == 1);
    CHECK(execute_menu_command(MenuCommand::Redo, state(), ops)); // restores it
    CHECK(entity_count() == 2);
    CHECK_FALSE(execute_menu_command(MenuCommand::Redo, state(), ops)); // nothing left to redo

    CHECK(execute_menu_command(MenuCommand::Undo, state(), ops));
    CHECK(execute_menu_command(MenuCommand::Undo, state(), ops)); // removes the created entity
    CHECK(entity_count() == 0);
    CHECK_FALSE(execute_menu_command(MenuCommand::Undo, state(), ops)); // history exhausted
}

TEST_CASE("Create commands add one undoable light or entity under the selection",
          "[editor][menu]") {
    Scene scene;
    SelectionState selection;
    EditHistory history;

    const auto count_lights = [&](aurore::ecs::LightType type) {
        std::size_t count = 0;
        for (auto [entity, light] : aurore::ecs::View<aurore::ecs::Light>(scene.registry())) {
            static_cast<void>(entity);
            count += light.type == type ? 1U : 0U;
        }
        return count;
    };
    const auto state = [&] {
        return MenuState{.can_undo = history.can_undo(),
                         .can_redo = history.can_redo(),
                         .has_selection = selection.selected(scene.registry()) != kNullEntity,
                         .gizmo_active = false};
    };
    MenuOperations ops;
    ops.undo = [&] { static_cast<void>(history.undo(scene, selection)); };
    ops.redo = [&] { static_cast<void>(history.redo(scene, selection)); };
    ops.create_empty_entity = [&] {
        static_cast<void>(history.create(scene, selection, selection.selected(scene.registry())));
    };
    ops.create_directional_light = [&] {
        static_cast<void>(history.create_light(scene, selection,
                                               selection.selected(scene.registry()),
                                               aurore::ecs::LightType::Directional));
    };
    ops.create_point_light = [&] {
        static_cast<void>(history.create_light(
            scene, selection, selection.selected(scene.registry()), aurore::ecs::LightType::Point));
    };

    CHECK(execute_menu_command(MenuCommand::CreateEmptyEntity, state(), ops));
    const Entity group = selection.selected(scene.registry());
    REQUIRE(group != kNullEntity);

    // With the group selected, the new light is its child and becomes the selection.
    CHECK(execute_menu_command(MenuCommand::CreatePointLight, state(), ops));
    const Entity point = selection.selected(scene.registry());
    REQUIRE(point != group);
    REQUIRE(scene.registry().has<aurore::scene::Parent>(point));
    CHECK(scene.registry().get<aurore::scene::Parent>(point).parent == group);
    CHECK(count_lights(aurore::ecs::LightType::Point) == 1);

    CHECK(execute_menu_command(MenuCommand::CreateDirectionalLight, state(), ops));
    CHECK(count_lights(aurore::ecs::LightType::Directional) == 1);

    // One undo per creation, newest first.
    CHECK(execute_menu_command(MenuCommand::Undo, state(), ops));
    CHECK(count_lights(aurore::ecs::LightType::Directional) == 0);
    CHECK(count_lights(aurore::ecs::LightType::Point) == 1);
    CHECK(execute_menu_command(MenuCommand::Undo, state(), ops));
    CHECK(count_lights(aurore::ecs::LightType::Point) == 0);
    CHECK(execute_menu_command(MenuCommand::Redo, state(), ops));
    CHECK(count_lights(aurore::ecs::LightType::Point) == 1);
}

TEST_CASE("Scene path text round-trips non-ASCII names losslessly", "[editor][menu]") {
    const std::filesystem::path original =
        std::filesystem::path(u8"projects") / u8"\u30b7\u30fc\u30f3" / u8"caf\u00e9.json";

    const std::string text = aurore::editor::scene_path_to_text(original);
    CHECK(text.find("caf\xc3\xa9") != std::string::npos);
    CHECK(aurore::editor::scene_path_from_text(text) == original);

    CHECK(aurore::editor::scene_path_from_text("").empty());
    CHECK(aurore::editor::scene_path_to_text(std::filesystem::path{}).empty());
}

TEST_CASE("The Play commands follow the Play state", "[editor][menu][play]") {
    const MenuState edit{};
    const MenuState playing{.playing = true};
    const MenuState paused{.playing = true, .paused = true};

    CHECK(command_enabled(MenuCommand::Play, edit));
    CHECK_FALSE(command_enabled(MenuCommand::Pause, edit));
    CHECK_FALSE(command_enabled(MenuCommand::Step, edit));
    CHECK_FALSE(command_enabled(MenuCommand::Stop, edit));

    CHECK_FALSE(command_enabled(MenuCommand::Play, playing));
    CHECK(command_enabled(MenuCommand::Pause, playing));
    CHECK_FALSE(command_enabled(MenuCommand::Step, playing));
    CHECK(command_enabled(MenuCommand::Stop, playing));

    CHECK(command_enabled(MenuCommand::Play, paused)); // resumes
    CHECK_FALSE(command_enabled(MenuCommand::Pause, paused));
    CHECK(command_enabled(MenuCommand::Step, paused));
    CHECK(command_enabled(MenuCommand::Stop, paused));

    // A gizmo drag blocks them like every scene command.
    MenuState dragging = paused;
    dragging.gizmo_active = true;
    for (const MenuCommand command :
         {MenuCommand::Play, MenuCommand::Pause, MenuCommand::Step, MenuCommand::Stop}) {
        CHECK_FALSE(command_enabled(command, dragging));
    }

    // Each runs exactly its own operation.
    struct Run {
        MenuCommand command;
        MenuState state;
        const char* operation;
    };
    const std::array<Run, 4> runs = {{
        {.command = MenuCommand::Play, .state = edit, .operation = "play"},
        {.command = MenuCommand::Pause, .state = playing, .operation = "pause"},
        {.command = MenuCommand::Step, .state = paused, .operation = "step"},
        {.command = MenuCommand::Stop, .state = playing, .operation = "stop"},
    }};
    for (const Run& run : runs) {
        Recorder recorder;
        const MenuOperations ops = recorder.ops();
        CHECK(execute_menu_command(run.command, run.state, ops));
        CHECK(recorder.calls == std::vector<std::string>{run.operation});
    }
    // A disabled Play command runs nothing.
    Recorder idle;
    const MenuOperations idle_ops = idle.ops();
    CHECK_FALSE(execute_menu_command(MenuCommand::Stop, edit, idle_ops));
    CHECK_FALSE(execute_menu_command(MenuCommand::Step, playing, idle_ops));
    CHECK(idle.calls.empty());

    // Mode indication, Ctrl+P and Escape.
    CHECK(editor_mode(edit) == EditorMode::Edit);
    CHECK(editor_mode(playing) == EditorMode::Playing);
    CHECK(editor_mode(paused) == EditorMode::Paused);
    CHECK(editor_mode_label(EditorMode::Edit) == nullptr);
    CHECK(std::string(editor_mode_label(EditorMode::Playing)) == "PLAYING");
    CHECK(std::string(editor_mode_label(EditorMode::Paused)) == "PAUSED");
    CHECK(play_toggle_command(edit) == MenuCommand::Play);
    CHECK(play_toggle_command(playing) == MenuCommand::Stop);
    CHECK(play_toggle_command(paused) == MenuCommand::Stop);
    CHECK(escape_command(edit) == MenuCommand::Quit);
    CHECK(escape_command(playing) == MenuCommand::Stop);
    CHECK(escape_command(paused) == MenuCommand::Stop);
}

TEST_CASE("The Play controls drive the real Play session", "[editor][menu][play]") {
    auto scene = std::make_unique<Scene>();
    auto& registry = scene->registry();
    const Entity floor = registry.create();
    registry.emplace<Transform>(floor, Transform{.position = {0.0F, -0.5F, 0.0F}});
    registry.emplace<aurore::ecs::RigidBody>(
        floor, aurore::ecs::RigidBody{.motion_type = aurore::physics::MotionType::Static});
    registry.emplace<aurore::ecs::Collider>(
        floor, aurore::ecs::Collider{
                   .shape = aurore::physics::BoxShape{.half_extents = {4.0F, 0.5F, 4.0F}}});
    const Entity box = registry.create();
    registry.emplace<Transform>(box, Transform{.position = {0.0F, 3.0F, 0.0F}});
    registry.emplace<aurore::ecs::RigidBody>(
        box, aurore::ecs::RigidBody{.motion_type = aurore::physics::MotionType::Dynamic});
    registry.emplace<aurore::ecs::Collider>(
        box, aurore::ecs::Collider{.shape = aurore::physics::SphereShape{.radius = 0.5F}});
    const Scene* authored = scene.get();

    SelectionState selection;
    selection.select(scene->registry(), box);
    PlaySession session;
    std::uint64_t ticks_before_step = 0;
    MenuOperations ops;
    ops.play = [&] {
        if (session.paused()) {
            session.resume();
            return;
        }
        static_cast<void>(session.play(scene, selection, [](Scene& /*runtime*/) {}));
    };
    ops.pause = [&] { session.pause(); };
    ops.step = [&] {
        ticks_before_step = session.stats().ticks;
        static_cast<void>(session.step_once(scene, selection));
    };
    ops.stop = [&] { static_cast<void>(session.stop(scene, selection)); };
    const auto state = [&] {
        return MenuState{.playing = session.playing(), .paused = session.paused()};
    };
    const auto box_height = [&] {
        const Entity selected = selection.selected(scene->registry());
        REQUIRE(selected != kNullEntity);
        return scene->registry().get<Transform>(selected).position.y;
    };

    // Ctrl+P starts Play.
    REQUIRE(execute_menu_command(play_toggle_command(state()), state(), ops));
    REQUIRE(session.playing());
    CHECK(editor_mode(state()) == EditorMode::Playing);
    CHECK(scene.get() != authored);
    REQUIRE(session.advance(scene, selection, 0.25F).stepped);
    const float fallen = box_height();
    CHECK(fallen < 3.0F);

    // Pause holds the pose; Step runs one tick; Play resumes.
    REQUIRE(execute_menu_command(MenuCommand::Pause, state(), ops));
    CHECK(editor_mode(state()) == EditorMode::Paused);
    CHECK_FALSE(session.advance(scene, selection, 0.25F).stepped);
    CHECK(box_height() == fallen);
    REQUIRE(execute_menu_command(MenuCommand::Step, state(), ops));
    CHECK(session.stats().ticks == ticks_before_step + 1);
    REQUIRE(execute_menu_command(MenuCommand::Play, state(), ops));
    CHECK(editor_mode(state()) == EditorMode::Playing);
    CHECK(session.advance(scene, selection, 0.25F).stepped);

    // Escape stops Play and restores the authored scene and selection.
    REQUIRE(execute_menu_command(escape_command(state()), state(), ops));
    CHECK_FALSE(session.playing());
    CHECK(scene.get() == authored);
    CHECK(selection.selected(scene->registry()) == box);
    CHECK(scene->registry().get<Transform>(box).position.y == 3.0F);
    CHECK(editor_mode(state()) == EditorMode::Edit);
    // In edit mode Escape is Quit again.
    CHECK(escape_command(state()) == MenuCommand::Quit);
}
