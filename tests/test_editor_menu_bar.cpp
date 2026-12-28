#include <aurore/core/utf8.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/hierarchy_components.hpp>

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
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
using aurore::editor::command_enabled;
using aurore::editor::command_name;
using aurore::editor::CommandRegistry;
using aurore::editor::CommandResult;
using aurore::editor::CommandStatus;
using aurore::editor::EditHistory;
using aurore::editor::editor_mode;
using aurore::editor::editor_mode_label;
using aurore::editor::EditorMode;
using aurore::editor::MenuCommand;
using aurore::editor::MenuOperations;
using aurore::editor::MenuState;
using aurore::editor::PlaySession;
using aurore::editor::register_menu_commands;
using aurore::editor::SelectionState;
using aurore::scene_io::Scene;
using aurore::world::Transform;

namespace {

constexpr std::array<MenuCommand, 42> kAllCommands = {
    MenuCommand::ImportMesh,
    MenuCommand::ImportEnvironment,
    MenuCommand::NewScene,
    MenuCommand::LoadScene,
    MenuCommand::SaveScene,
    MenuCommand::SaveSceneAs,
    MenuCommand::Quit,
    MenuCommand::Undo,
    MenuCommand::Redo,
    MenuCommand::Duplicate,
    MenuCommand::Delete,
    MenuCommand::Rename,
    MenuCommand::SelectAll,
    MenuCommand::FrameSelected,
    MenuCommand::ToolSelect,
    MenuCommand::ToolMove,
    MenuCommand::ToolRotate,
    MenuCommand::ToolScale,
    MenuCommand::ToggleLocalAxes,
    MenuCommand::ToggleSnap,
    MenuCommand::CreateEmptyEntity,
    MenuCommand::CreateDirectionalLight,
    MenuCommand::CreatePointLight,
    MenuCommand::CreateSpotLight,
    MenuCommand::CreateTerrain,
    MenuCommand::CreateVegetation,
    MenuCommand::CommandPalette,
    MenuCommand::ToggleAssetsPanel,
    MenuCommand::ToggleLogPanel,
    MenuCommand::ViewLit,
    MenuCommand::ViewUnlit,
    MenuCommand::ResetLayout,
    MenuCommand::ToggleShowAllColliders,
    MenuCommand::ToggleHalfResolution,
    MenuCommand::QualityLow,
    MenuCommand::QualityMedium,
    MenuCommand::QualityHigh,
    MenuCommand::QualityUltra,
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
            .refusal = {},
            .unsaved = {},
            .ask_unsaved = {},
            .interactive = {},
            .choose_mesh_to_import =
                [this] {
                    calls.emplace_back("choose_mesh");
                    return mesh_choice;
                },
            .import_mesh =
                [this](const std::filesystem::path& p) {
                    calls.push_back("import:" + p.string());
                    return CommandResult::success();
                },
            .choose_environment_to_import =
                [this] {
                    calls.emplace_back("choose_environment");
                    return environment_choice;
                },
            .import_environment =
                [this](const std::filesystem::path& p) {
                    calls.push_back("import_environment:" + p.string());
                    return CommandResult::success();
                },
            .new_scene =
                [this] {
                    calls.emplace_back("new_scene");
                    return CommandResult::success();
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
                [this](const std::filesystem::path& p) {
                    calls.push_back("load:" + p.string());
                    return CommandResult::success();
                },
            .save_scene =
                [this](const std::filesystem::path& p) {
                    calls.push_back("save:" + p.string());
                    return CommandResult::success();
                },
            .quit =
                [this] {
                    calls.emplace_back("quit");
                    return CommandResult::success();
                },
            .undo =
                [this] {
                    calls.emplace_back("undo");
                    return CommandResult::success();
                },
            .redo =
                [this] {
                    calls.emplace_back("redo");
                    return CommandResult::success();
                },
            .duplicate =
                [this] {
                    calls.emplace_back("duplicate");
                    return CommandResult::success();
                },
            .delete_selected =
                [this] {
                    calls.emplace_back("delete");
                    return CommandResult::success();
                },
            .rename =
                [this] {
                    calls.emplace_back("rename");
                    return CommandResult::success();
                },
            .select_all =
                [this] {
                    calls.emplace_back("select_all");
                    return CommandResult::success();
                },
            .frame_selected =
                [this] {
                    calls.emplace_back("frame");
                    return CommandResult::success();
                },
            .set_tool =
                [this](aurore::editor::kit::GizmoTool tool) {
                    calls.push_back("tool:" + std::to_string(static_cast<int>(tool)));
                    return CommandResult::success();
                },
            .toggle_local_axes =
                [this] {
                    calls.emplace_back("toggle_local_axes");
                    return CommandResult::success();
                },
            .toggle_snap =
                [this] {
                    calls.emplace_back("toggle_snap");
                    return CommandResult::success();
                },
            .create_empty_entity =
                [this] {
                    calls.emplace_back("create_empty");
                    return CommandResult::success();
                },
            .create_directional_light =
                [this] {
                    calls.emplace_back("create_directional");
                    return CommandResult::success();
                },
            .create_point_light =
                [this] {
                    calls.emplace_back("create_point");
                    return CommandResult::success();
                },
            .create_spot_light =
                [this] {
                    calls.emplace_back("create_spot");
                    return CommandResult::success();
                },
            .create_terrain =
                [this] {
                    calls.emplace_back("create_terrain");
                    return CommandResult::success();
                },
            .create_vegetation =
                [this] {
                    calls.emplace_back("create_vegetation");
                    return CommandResult::success();
                },
            .open_palette =
                [this] {
                    calls.emplace_back("open_palette");
                    return CommandResult::success();
                },
            .toggle_assets_panel =
                [this] {
                    calls.emplace_back("toggle_assets");
                    return CommandResult::success();
                },
            .toggle_log_panel =
                [this] {
                    calls.emplace_back("toggle_log");
                    return CommandResult::success();
                },
            .set_lit =
                [this](bool lit) {
                    calls.emplace_back(lit ? "lit" : "unlit");
                    return CommandResult::success();
                },
            .reset_layout =
                [this] {
                    calls.emplace_back("reset_layout");
                    return CommandResult::success();
                },
            .toggle_show_all_colliders =
                [this] {
                    calls.emplace_back("toggle_colliders");
                    return CommandResult::success();
                },
            .toggle_half_resolution =
                [this] {
                    calls.emplace_back("toggle_half_resolution");
                    return CommandResult::success();
                },
            .set_quality =
                [this](aurore::scene_renderer::QualityLevel level) {
                    calls.push_back(std::string("quality:") +
                                    aurore::scene_renderer::quality_level_name(level));
                    return CommandResult::success();
                },
            .play =
                [this] {
                    calls.emplace_back("play");
                    return CommandResult::success();
                },
            .pause =
                [this] {
                    calls.emplace_back("pause");
                    return CommandResult::success();
                },
            .step =
                [this] {
                    calls.emplace_back("step");
                    return CommandResult::success();
                },
            .stop =
                [this] {
                    calls.emplace_back("stop");
                    return CommandResult::success();
                },
        };
    }
};

// Runs `command` the way the editor does: through a registry built from `state` and `ops`.
// True when the command ran and succeeded.
bool execute_menu_command(MenuCommand command, const MenuState& state, const MenuOperations& ops) {
    CommandRegistry registry;
    register_menu_commands(registry, [state] { return state; }, ops);
    return registry.run(command_name(command)).ok();
}

MenuState everything_available() {
    return MenuState{
        .can_undo = true, .can_redo = true, .has_selection = true, .gizmo_active = false};
}

} // namespace

TEST_CASE("Each command is enabled only when its operation can do something", "[editor][menu]") {
    const MenuState none{};
    CHECK(command_enabled(MenuCommand::Quit, none));
    CHECK(command_enabled(MenuCommand::ImportEnvironment, none));
    CHECK(command_enabled(MenuCommand::NewScene, none));
    CHECK(command_enabled(MenuCommand::LoadScene, none));
    CHECK(command_enabled(MenuCommand::SaveScene, none));
    CHECK(command_enabled(MenuCommand::SaveSceneAs, none));
    CHECK_FALSE(command_enabled(MenuCommand::Undo, none));
    CHECK_FALSE(command_enabled(MenuCommand::Redo, none));
    CHECK_FALSE(command_enabled(MenuCommand::Duplicate, none));
    CHECK_FALSE(command_enabled(MenuCommand::Delete, none));
    CHECK_FALSE(command_enabled(MenuCommand::Rename, none));
    CHECK_FALSE(command_enabled(MenuCommand::FrameSelected, none));
    CHECK(command_enabled(MenuCommand::ToolRotate, none));

    CHECK(command_enabled(MenuCommand::Undo, MenuState{.can_undo = true}));
    CHECK_FALSE(command_enabled(MenuCommand::Redo, MenuState{.can_undo = true}));
    CHECK(command_enabled(MenuCommand::Redo, MenuState{.can_redo = true}));
    CHECK(command_enabled(MenuCommand::Duplicate, MenuState{.has_selection = true}));
    CHECK(command_enabled(MenuCommand::Delete, MenuState{.has_selection = true}));
    CHECK(command_enabled(MenuCommand::Rename, MenuState{.has_selection = true}));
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
        const std::array<std::pair<MenuCommand, const char*>, 33> cases = {{
            {MenuCommand::Quit, "quit"},
            {MenuCommand::NewScene, "new_scene"},
            {MenuCommand::Undo, "undo"},
            {MenuCommand::Redo, "redo"},
            {MenuCommand::Duplicate, "duplicate"},
            {MenuCommand::Delete, "delete"},
            {MenuCommand::Rename, "rename"},
            {MenuCommand::SelectAll, "select_all"},
            {MenuCommand::FrameSelected, "frame"},
            {MenuCommand::ToolSelect, "tool:0"},
            {MenuCommand::ToolMove, "tool:1"},
            {MenuCommand::ToolRotate, "tool:2"},
            {MenuCommand::ToolScale, "tool:3"},
            {MenuCommand::ToggleLocalAxes, "toggle_local_axes"},
            {MenuCommand::ToggleSnap, "toggle_snap"},
            {MenuCommand::CreateEmptyEntity, "create_empty"},
            {MenuCommand::CreateDirectionalLight, "create_directional"},
            {MenuCommand::CreatePointLight, "create_point"},
            {MenuCommand::CreateSpotLight, "create_spot"},
            {MenuCommand::CreateTerrain, "create_terrain"},
            {MenuCommand::CreateVegetation, "create_vegetation"},
            {MenuCommand::CommandPalette, "open_palette"},
            {MenuCommand::ToggleAssetsPanel, "toggle_assets"},
            {MenuCommand::ToggleShowAllColliders, "toggle_colliders"},
            {MenuCommand::ToggleLogPanel, "toggle_log"},
            {MenuCommand::ViewLit, "lit"},
            {MenuCommand::ViewUnlit, "unlit"},
            {MenuCommand::ResetLayout, "reset_layout"},
            {MenuCommand::ToggleHalfResolution, "toggle_half_resolution"},
            {MenuCommand::QualityLow, "quality:low"},
            {MenuCommand::QualityMedium, "quality:medium"},
            {MenuCommand::QualityHigh, "quality:high"},
            {MenuCommand::QualityUltra, "quality:ultra"},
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
    ops.undo = [&] {
        static_cast<void>(history.undo(scene, selection));
        return CommandResult::success();
    };
    ops.redo = [&] {
        static_cast<void>(history.redo(scene, selection));
        return CommandResult::success();
    };
    ops.duplicate = [&] {
        static_cast<void>(
            history.duplicate(scene, selection, selection.selected(scene.registry())));
        return CommandResult::success();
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

    const auto count_lights = [&](aurore::world::LightType type) {
        std::size_t count = 0;
        for (auto [entity, light] : aurore::ecs::View<aurore::world::Light>(scene.registry())) {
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
    ops.undo = [&] {
        static_cast<void>(history.undo(scene, selection));
        return CommandResult::success();
    };
    ops.redo = [&] {
        static_cast<void>(history.redo(scene, selection));
        return CommandResult::success();
    };
    ops.create_empty_entity = [&] {
        static_cast<void>(history.create(scene, selection, selection.selected(scene.registry())));
        return CommandResult::success();
    };
    ops.create_directional_light = [&] {
        static_cast<void>(history.create_light(scene, selection,
                                               selection.selected(scene.registry()),
                                               aurore::world::LightType::Directional));
        return CommandResult::success();
    };
    ops.create_point_light = [&] {
        static_cast<void>(history.create_light(scene, selection,
                                               selection.selected(scene.registry()),
                                               aurore::world::LightType::Point));
        return CommandResult::success();
    };

    CHECK(execute_menu_command(MenuCommand::CreateEmptyEntity, state(), ops));
    const Entity group = selection.selected(scene.registry());
    REQUIRE(group != kNullEntity);

    // With the group selected, the new light is its child and becomes the selection.
    CHECK(execute_menu_command(MenuCommand::CreatePointLight, state(), ops));
    const Entity point = selection.selected(scene.registry());
    REQUIRE(point != group);
    REQUIRE(scene.registry().has<aurore::world::Parent>(point));
    CHECK(scene.registry().get<aurore::world::Parent>(point).parent == group);
    CHECK(count_lights(aurore::world::LightType::Point) == 1);

    CHECK(execute_menu_command(MenuCommand::CreateDirectionalLight, state(), ops));
    CHECK(count_lights(aurore::world::LightType::Directional) == 1);

    // One undo per creation, newest first.
    CHECK(execute_menu_command(MenuCommand::Undo, state(), ops));
    CHECK(count_lights(aurore::world::LightType::Directional) == 0);
    CHECK(count_lights(aurore::world::LightType::Point) == 1);
    CHECK(execute_menu_command(MenuCommand::Undo, state(), ops));
    CHECK(count_lights(aurore::world::LightType::Point) == 0);
    CHECK(execute_menu_command(MenuCommand::Redo, state(), ops));
    CHECK(count_lights(aurore::world::LightType::Point) == 1);
}

TEST_CASE("Scene path text round-trips non-ASCII names losslessly", "[editor][menu]") {
    const std::filesystem::path original =
        std::filesystem::path(u8"projects") / u8"\u30b7\u30fc\u30f3" / u8"caf\u00e9.json";

    const std::string text = aurore::core::to_utf8(original);
    CHECK(text.find("caf\xc3\xa9") != std::string::npos);
    CHECK(aurore::core::path_from_utf8(text) == original);

    CHECK(aurore::core::path_from_utf8("").empty());
    CHECK(aurore::core::to_utf8(std::filesystem::path{}).empty());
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

    // Mode indication.
    CHECK(editor_mode(edit) == EditorMode::Edit);
    CHECK(editor_mode(playing) == EditorMode::Playing);
    CHECK(editor_mode(paused) == EditorMode::Paused);
    CHECK(editor_mode_label(EditorMode::Edit) == nullptr);
    CHECK(std::string(editor_mode_label(EditorMode::Playing)) == "PLAYING");
    CHECK(std::string(editor_mode_label(EditorMode::Paused)) == "PAUSED");
}

TEST_CASE("The Play controls drive the real Play session", "[editor][menu][play]") {
    auto scene = std::make_unique<Scene>();
    auto& registry = scene->registry();
    const Entity floor = registry.create();
    registry.emplace<Transform>(floor, Transform{.position = {0.0F, -0.5F, 0.0F}});
    registry.emplace<aurore::world::RigidBody>(
        floor, aurore::world::RigidBody{.motion_type = aurore::physics::MotionType::Static});
    registry.emplace<aurore::world::Collider>(
        floor, aurore::world::Collider{
                   .shape = aurore::physics::BoxShape{.half_extents = {4.0F, 0.5F, 4.0F}}});
    const Entity box = registry.create();
    registry.emplace<Transform>(box, Transform{.position = {0.0F, 3.0F, 0.0F}});
    registry.emplace<aurore::world::RigidBody>(
        box, aurore::world::RigidBody{.motion_type = aurore::physics::MotionType::Dynamic});
    registry.emplace<aurore::world::Collider>(
        box, aurore::world::Collider{.shape = aurore::physics::SphereShape{.radius = 0.5F}});
    const Scene* authored = scene.get();

    SelectionState selection;
    selection.select(scene->registry(), box);
    PlaySession session;
    std::uint64_t ticks_before_step = 0;
    MenuOperations ops;
    ops.play = [&] {
        if (session.paused()) {
            session.resume();
            return CommandResult::success();
        }
        static_cast<void>(session.play(scene, selection, [](Scene& /*runtime*/) {}));
        return CommandResult::success();
    };
    ops.pause = [&] {
        session.pause();
        return CommandResult::success();
    };
    ops.step = [&] {
        ticks_before_step = session.stats().ticks;
        static_cast<void>(session.step_once(scene, selection));
        return CommandResult::success();
    };
    ops.stop = [&] {
        static_cast<void>(session.stop(scene, selection));
        return CommandResult::success();
    };
    const auto state = [&] {
        return MenuState{.playing = session.playing(), .paused = session.paused()};
    };
    const auto box_height = [&] {
        const Entity selected = selection.selected(scene->registry());
        REQUIRE(selected != kNullEntity);
        return scene->registry().get<Transform>(selected).position.y;
    };

    REQUIRE(execute_menu_command(MenuCommand::Play, state(), ops));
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

    // Stop restores the authored scene and selection.
    REQUIRE(execute_menu_command(MenuCommand::Stop, state(), ops));
    CHECK_FALSE(session.playing());
    CHECK(scene.get() == authored);
    CHECK(selection.selected(scene->registry()) == box);
    CHECK(scene->registry().get<Transform>(box).position.y == 3.0F);
    CHECK(editor_mode(state()) == EditorMode::Edit);
}

TEST_CASE("Every menu command has a stable registry name", "[editor][menu][commands]") {
    std::vector<std::string> names;
    for (const MenuCommand command : kAllCommands) {
        const std::string name = command_name(command);
        CHECK_FALSE(name.empty());
        CHECK(std::ranges::find(names, name) == names.end());
        CHECK(aurore::editor::menu_command_named(name) == command);
        CHECK(std::string(aurore::editor::menu_description(command)).size() > 10);
        names.push_back(name);
    }
    // The automation endpoint and scenarios (M41) call these names.
    CHECK(std::string(command_name(MenuCommand::ImportMesh)) == "file.import_mesh");
    CHECK(std::string(command_name(MenuCommand::SaveSceneAs)) == "file.save_scene_as");
    CHECK(std::string(command_name(MenuCommand::NewScene)) == "file.new_scene");
    CHECK(std::string(command_name(MenuCommand::Undo)) == "edit.undo");
    CHECK(std::string(command_name(MenuCommand::FrameSelected)) == "edit.frame_selected");
    CHECK(std::string(command_name(MenuCommand::CreatePointLight)) == "create.point_light");
    CHECK(std::string(command_name(MenuCommand::CreateSpotLight)) == "create.spot_light");
    CHECK(std::string(command_name(MenuCommand::ToggleAssetsPanel)) == "view.toggle_assets_panel");
    CHECK(std::string(command_name(MenuCommand::Stop)) == "play.stop");
    CHECK_FALSE(aurore::editor::menu_command_named("edit.nothing").has_value());
}

TEST_CASE("The menu registers every command with its label and arguments",
          "[editor][menu][commands]") {
    Recorder recorder;
    CommandRegistry registry;
    register_menu_commands(registry, [] { return everything_available(); }, recorder.ops());

    const auto specs = registry.list();
    REQUIRE(specs.size() == kAllCommands.size());
    for (std::size_t i = 0; i < kAllCommands.size(); ++i) {
        CHECK(specs[i]->name == command_name(kAllCommands[i]));
        CHECK(specs[i]->label == aurore::editor::menu_label(kAllCommands[i]));
        const bool takes_path = kAllCommands[i] == MenuCommand::ImportMesh ||
                                kAllCommands[i] == MenuCommand::ImportEnvironment ||
                                kAllCommands[i] == MenuCommand::LoadScene ||
                                kAllCommands[i] == MenuCommand::SaveSceneAs;
        const nlohmann::json schema = aurore::editor::argument_schema(*specs[i]);
        CHECK(schema["required"] == nlohmann::json::array());
        CHECK(schema["properties"].contains("path") == takes_path);
        if (takes_path) {
            CHECK(schema["properties"]["path"]["format"] == "path");
        }
        const bool drops_work = kAllCommands[i] == MenuCommand::Quit ||
                                kAllCommands[i] == MenuCommand::NewScene ||
                                kAllCommands[i] == MenuCommand::LoadScene;
        CHECK(schema["properties"].contains("discard") == drops_work);
    }
    CHECK(recorder.calls.empty());
}

TEST_CASE("A disabled menu command says why", "[editor][menu][commands]") {
    using aurore::editor::command_disabled_reason;
    const MenuState none{};
    CHECK(std::string(command_disabled_reason(MenuCommand::Undo, none)) == "nothing to undo");
    CHECK(std::string(command_disabled_reason(MenuCommand::Redo, none)) == "nothing to redo");
    CHECK(std::string(command_disabled_reason(MenuCommand::Duplicate, none)) ==
          "no entity is selected");
    CHECK(std::string(command_disabled_reason(MenuCommand::Stop, none)) == "not playing");
    CHECK(std::string(command_disabled_reason(MenuCommand::Pause, none)) == "not playing");
    CHECK(std::string(command_disabled_reason(MenuCommand::Step, MenuState{.playing = true})) ==
          "Step runs only while Play is paused");
    CHECK(std::string(command_disabled_reason(MenuCommand::Play, MenuState{.playing = true})) ==
          "Play is already running");
    CHECK(command_disabled_reason(MenuCommand::CreateTerrain, none) == nullptr);
    MenuState dragging = everything_available();
    dragging.gizmo_active = true;
    CHECK(std::string(command_disabled_reason(MenuCommand::SaveScene, dragging)) ==
          "a gizmo drag owns the input");
    CHECK(command_disabled_reason(MenuCommand::Quit, dragging) == nullptr);

    Recorder recorder;
    CommandRegistry registry;
    register_menu_commands(registry, [] { return MenuState{}; }, recorder.ops());
    const CommandResult refused = registry.run("edit.undo");
    CHECK(refused.status == CommandStatus::Refused);
    CHECK(refused.message == "nothing to undo");
    CHECK(recorder.calls.empty());
}

TEST_CASE("A path argument replaces the dialog", "[editor][menu][commands]") {
    Recorder recorder;
    CommandRegistry registry;
    register_menu_commands(registry, [] { return everything_available(); }, recorder.ops());

    CHECK(registry.run("file.load_scene", {{"path", "levels/one.json"}}).ok());
    CHECK(registry.run("file.save_scene_as", {{"path", "levels/two.json"}}).ok());
    CHECK(registry.run("file.import_mesh", {{"path", "models/rock.glb"}}).ok());
    CHECK(registry.run("file.import_environment", {{"path", "skies/dawn.hdr"}}).ok());
    CHECK(recorder.calls == std::vector<std::string>{"load:levels/one.json", "save:levels/two.json",
                                                     "import:models/rock.glb",
                                                     "import_environment:skies/dawn.hdr"});
}

TEST_CASE("Quit, New and Load ask before unsaved work is lost", "[editor][menu][commands]") {
    Recorder recorder;
    MenuOperations ops = recorder.ops();
    bool unsaved = true;
    bool interactive = true;
    std::vector<std::string> asked;
    ops.unsaved = [&unsaved] { return unsaved; };
    ops.interactive = [&interactive] { return interactive; };
    ops.ask_unsaved = [&asked](MenuCommand command, const nlohmann::json& arguments) {
        asked.push_back(std::string(command_name(command)) + arguments.dump());
    };
    CommandRegistry registry;
    register_menu_commands(registry, [] { return everything_available(); }, ops);
    const nlohmann::json path = {{"path", "levels/one.json"}};

    // Nothing runs, not even the file dialog of Load.
    CHECK(registry.run("file.quit").status == CommandStatus::Cancelled);
    CHECK(registry.run("file.new_scene", nullptr).status == CommandStatus::Cancelled);
    CHECK(registry.run("file.load_scene").status == CommandStatus::Cancelled);
    CHECK(registry.run("file.load_scene", path).status == CommandStatus::Cancelled);
    CHECK(asked == std::vector<std::string>{"file.quit{}", "file.new_scene{}", "file.load_scene{}",
                                            R"(file.load_scene{"path":"levels/one.json"})"});
    CHECK(recorder.calls.empty());
    CHECK(registry.run("file.save_scene_as", path).ok());

    // Without a user it is a refusal, and no file dialog opens either.
    asked.clear();
    recorder.calls.clear();
    interactive = false;
    for (const char* name : {"file.quit", "file.new_scene"}) {
        const CommandResult refused = registry.run(name);
        CHECK(refused.status == CommandStatus::Refused);
        CHECK(refused.message ==
              R"(unsaved changes: save first, or drop them with "discard": true)");
    }
    CHECK(registry.run("file.load_scene", path).status == CommandStatus::Refused);
    unsaved = false;
    for (const char* name :
         {"file.load_scene", "file.save_scene_as", "file.import_mesh", "file.import_environment"}) {
        const CommandResult refused = registry.run(name);
        CHECK(refused.status == CommandStatus::Refused);
        CHECK(refused.message == R"(give a "path": no file dialog opens for automation)");
    }
    CHECK(recorder.calls.empty());
    CHECK(registry.run("file.load_scene", path).ok());

    unsaved = true;
    CHECK(registry.run("file.quit", {{"discard", false}}).status == CommandStatus::Refused);
    CHECK(registry.run("file.quit", {{"discard", true}}).ok());
    CHECK(registry.run("file.new_scene", {{"discard", true}}).ok());
    CHECK(asked.empty());
    CHECK(recorder.calls == std::vector<std::string>{"load:levels/one.json", "quit", "new_scene"});
}

TEST_CASE("A closed dialog is Cancelled and bad arguments run nothing",
          "[editor][menu][commands]") {
    Recorder recorder;
    CommandRegistry registry;
    register_menu_commands(registry, [] { return everything_available(); }, recorder.ops());

    const CommandResult cancelled = registry.run("file.load_scene");
    CHECK(cancelled.status == CommandStatus::Cancelled);
    CHECK(cancelled.message == "file.load_scene: no file chosen");
    CHECK(recorder.calls == std::vector<std::string>{"choose_open"});

    recorder.calls.clear();
    CHECK(registry.run("file.load_scene", {{"path", 3}}).status == CommandStatus::InvalidArguments);
    CHECK(registry.run("file.save_scene", {{"path", "x.json"}}).status ==
          CommandStatus::InvalidArguments);
    CHECK(recorder.calls.empty());
}

TEST_CASE("The editor's refusal stops a command before its dialog", "[editor][menu][commands]") {
    Recorder recorder;
    MenuOperations ops = recorder.ops();
    ops.refusal = [](MenuCommand command) -> std::optional<std::string> {
        if (command == MenuCommand::ImportMesh || command == MenuCommand::SaveScene) {
            return std::string("Stop Play first");
        }
        return std::nullopt;
    };
    CommandRegistry registry;
    register_menu_commands(registry, [] { return everything_available(); }, std::move(ops));

    for (const char* name : {"file.import_mesh", "file.save_scene"}) {
        const CommandResult refused = registry.run(name);
        CHECK(refused.status == CommandStatus::Refused);
        CHECK(refused.message == "Stop Play first");
    }
    CHECK(recorder.calls.empty());
    CHECK(registry.run("edit.undo").ok());
    CHECK(recorder.calls == std::vector<std::string>{"undo"});
}

TEST_CASE("A menu command returns its operation's result", "[editor][menu][commands]") {
    Recorder recorder;
    MenuOperations ops = recorder.ops();
    ops.import_mesh = [](const std::filesystem::path&) {
        return CommandResult::failed("not a glTF file");
    };
    ops.create_point_light = [] {
        return CommandResult::success("Created point light 4:0",
                                      nlohmann::json{{"entity", {{"index", 4}}}});
    };
    CommandRegistry registry;
    register_menu_commands(registry, [] { return everything_available(); }, std::move(ops));

    const CommandResult failed = registry.run("file.import_mesh", {{"path", "bad.glb"}});
    CHECK(failed.status == CommandStatus::Failed);
    CHECK(failed.message == "not a glTF file");
    const CommandResult created = registry.run("create.point_light");
    CHECK(created.ok());
    CHECK(created.data["entity"]["index"] == 4);
}
