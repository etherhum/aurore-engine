#include "menu_bar.hpp"

#include <aurore/core/utf8.hpp>

#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace aurore::editor {

namespace {

constexpr std::array<MenuCommand, 42> kMenuCommands = {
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

// The commands whose file comes from a dialog, or from their optional "path" argument.
bool takes_path(MenuCommand command) noexcept {
    return command == MenuCommand::ImportMesh || command == MenuCommand::ImportEnvironment ||
           command == MenuCommand::LoadScene || command == MenuCommand::SaveSceneAs;
}

// The commands that end the present scene.
bool drops_work(MenuCommand command) noexcept {
    return command == MenuCommand::Quit || command == MenuCommand::NewScene ||
           command == MenuCommand::LoadScene;
}

// A file chosen by the "path" argument when given, otherwise by the dialog.
std::optional<std::filesystem::path>
chosen_path(const nlohmann::json& arguments,
            const std::function<std::optional<std::filesystem::path>()>& dialog) {
    if (const auto path = arguments.find("path"); path != arguments.end()) {
        return core::path_from_utf8(path->get<std::string>());
    }
    return dialog();
}

CommandResult cancelled_dialog(MenuCommand command) {
    return CommandResult::cancelled(std::string(command_name(command)) + ": no file chosen");
}

CommandResult execute(MenuCommand command, const nlohmann::json& arguments,
                      const MenuOperations& ops) {
    if (ops.refusal) {
        if (std::optional<std::string> refusal = ops.refusal(command)) {
            return CommandResult::refused(std::move(*refusal));
        }
    }
    const bool interactive = !ops.interactive || ops.interactive();
    if (!interactive && takes_path(command) && !arguments.contains("path")) {
        return CommandResult::refused("give a \"path\": no file dialog opens for automation");
    }
    if (drops_work(command) && !(arguments.is_object() && arguments.value("discard", false)) &&
        ops.unsaved && ops.unsaved()) {
        if (!interactive) {
            return CommandResult::refused(
                "unsaved changes: save first, or drop them with \"discard\": true");
        }
        ops.ask_unsaved(command, arguments);
        return CommandResult::cancelled("the user is asked about unsaved changes");
    }
    switch (command) {
    case MenuCommand::ImportMesh: {
        const std::optional<std::filesystem::path> chosen =
            chosen_path(arguments, ops.choose_mesh_to_import);
        return chosen.has_value() ? ops.import_mesh(*chosen) : cancelled_dialog(command);
    }
    case MenuCommand::ImportEnvironment: {
        const std::optional<std::filesystem::path> chosen =
            chosen_path(arguments, ops.choose_environment_to_import);
        return chosen.has_value() ? ops.import_environment(*chosen) : cancelled_dialog(command);
    }
    case MenuCommand::NewScene:
        return ops.new_scene();
    case MenuCommand::LoadScene: {
        const std::optional<std::filesystem::path> chosen =
            chosen_path(arguments, ops.choose_scene_to_open);
        return chosen.has_value() ? ops.load_scene(*chosen) : cancelled_dialog(command);
    }
    case MenuCommand::SaveScene:
        return ops.save_scene(ops.current_scene_path());
    case MenuCommand::SaveSceneAs: {
        const std::optional<std::filesystem::path> chosen =
            chosen_path(arguments, ops.choose_scene_to_save);
        return chosen.has_value() ? ops.save_scene(*chosen) : cancelled_dialog(command);
    }
    case MenuCommand::Quit:
        return ops.quit();
    case MenuCommand::Undo:
        return ops.undo();
    case MenuCommand::Redo:
        return ops.redo();
    case MenuCommand::Duplicate:
        return ops.duplicate();
    case MenuCommand::Delete:
        return ops.delete_selected();
    case MenuCommand::Rename:
        return ops.rename();
    case MenuCommand::SelectAll:
        return ops.select_all();
    case MenuCommand::FrameSelected:
        return ops.frame_selected();
    case MenuCommand::ToolSelect:
        return ops.set_tool(kit::GizmoTool::None);
    case MenuCommand::ToolMove:
        return ops.set_tool(kit::GizmoTool::Move);
    case MenuCommand::ToolRotate:
        return ops.set_tool(kit::GizmoTool::Rotate);
    case MenuCommand::ToolScale:
        return ops.set_tool(kit::GizmoTool::Scale);
    case MenuCommand::ToggleLocalAxes:
        return ops.toggle_local_axes();
    case MenuCommand::ToggleSnap:
        return ops.toggle_snap();
    case MenuCommand::CreateEmptyEntity:
        return ops.create_empty_entity();
    case MenuCommand::CreateDirectionalLight:
        return ops.create_directional_light();
    case MenuCommand::CreatePointLight:
        return ops.create_point_light();
    case MenuCommand::CreateSpotLight:
        return ops.create_spot_light();
    case MenuCommand::CreateTerrain:
        return ops.create_terrain();
    case MenuCommand::CreateVegetation:
        return ops.create_vegetation();
    case MenuCommand::CommandPalette:
        return ops.open_palette();
    case MenuCommand::ToggleAssetsPanel:
        return ops.toggle_assets_panel();
    case MenuCommand::ToggleLogPanel:
        return ops.toggle_log_panel();
    case MenuCommand::ViewLit:
        return ops.set_lit(true);
    case MenuCommand::ViewUnlit:
        return ops.set_lit(false);
    case MenuCommand::ResetLayout:
        return ops.reset_layout();
    case MenuCommand::ToggleShowAllColliders:
        return ops.toggle_show_all_colliders();
    case MenuCommand::ToggleHalfResolution:
        return ops.toggle_half_resolution();
    case MenuCommand::QualityLow:
    case MenuCommand::QualityMedium:
    case MenuCommand::QualityHigh:
    case MenuCommand::QualityUltra:
        return ops.set_quality(*menu_quality_level(command));
    case MenuCommand::Play:
        return ops.play();
    case MenuCommand::Pause:
        return ops.pause();
    case MenuCommand::Step:
        return ops.step();
    case MenuCommand::Stop:
        return ops.stop();
    }
    return CommandResult::failed("unhandled menu command");
}

} // namespace

const char* command_name(MenuCommand command) noexcept {
    switch (command) {
    case MenuCommand::ImportMesh:
        return "file.import_mesh";
    case MenuCommand::ImportEnvironment:
        return "file.import_environment";
    case MenuCommand::NewScene:
        return "file.new_scene";
    case MenuCommand::LoadScene:
        return "file.load_scene";
    case MenuCommand::SaveScene:
        return "file.save_scene";
    case MenuCommand::SaveSceneAs:
        return "file.save_scene_as";
    case MenuCommand::Quit:
        return "file.quit";
    case MenuCommand::Undo:
        return "edit.undo";
    case MenuCommand::Redo:
        return "edit.redo";
    case MenuCommand::Duplicate:
        return "edit.duplicate";
    case MenuCommand::Delete:
        return "edit.delete";
    case MenuCommand::Rename:
        return "edit.rename";
    case MenuCommand::SelectAll:
        return "edit.select_all";
    case MenuCommand::FrameSelected:
        return "edit.frame_selected";
    case MenuCommand::ToolSelect:
        return "tool.select";
    case MenuCommand::ToolMove:
        return "tool.move";
    case MenuCommand::ToolRotate:
        return "tool.rotate";
    case MenuCommand::ToolScale:
        return "tool.scale";
    case MenuCommand::ToggleLocalAxes:
        return "tool.toggle_local_axes";
    case MenuCommand::ToggleSnap:
        return "tool.toggle_snap";
    case MenuCommand::CreateEmptyEntity:
        return "create.empty_entity";
    case MenuCommand::CreateDirectionalLight:
        return "create.directional_light";
    case MenuCommand::CreatePointLight:
        return "create.point_light";
    case MenuCommand::CreateSpotLight:
        return "create.spot_light";
    case MenuCommand::CreateTerrain:
        return "create.terrain";
    case MenuCommand::CreateVegetation:
        return "create.vegetation";
    case MenuCommand::CommandPalette:
        return "view.command_palette";
    case MenuCommand::ToggleAssetsPanel:
        return "view.toggle_assets_panel";
    case MenuCommand::ToggleLogPanel:
        return "view.toggle_log_panel";
    case MenuCommand::ViewLit:
        return "view.lit";
    case MenuCommand::ViewUnlit:
        return "view.unlit";
    case MenuCommand::ResetLayout:
        return "view.reset_layout";
    case MenuCommand::ToggleShowAllColliders:
        return "view.toggle_show_all_colliders";
    case MenuCommand::ToggleHalfResolution:
        return "view.toggle_half_resolution";
    case MenuCommand::QualityLow:
        return "view.quality_low";
    case MenuCommand::QualityMedium:
        return "view.quality_medium";
    case MenuCommand::QualityHigh:
        return "view.quality_high";
    case MenuCommand::QualityUltra:
        return "view.quality_ultra";
    case MenuCommand::Play:
        return "play.play";
    case MenuCommand::Pause:
        return "play.pause";
    case MenuCommand::Step:
        return "play.step";
    case MenuCommand::Stop:
        return "play.stop";
    }
    return "";
}

std::optional<MenuCommand> menu_command_named(std::string_view name) noexcept {
    for (const MenuCommand command : kMenuCommands) {
        if (name == command_name(command)) {
            return command;
        }
    }
    return std::nullopt;
}

const char* command_disabled_reason(MenuCommand command, const MenuState& state) noexcept {
    if (command == MenuCommand::Quit) {
        return nullptr;
    }
    if (state.gizmo_active) {
        return "a gizmo drag owns the input";
    }
    switch (command) {
    case MenuCommand::Undo:
        return state.can_undo ? nullptr : "nothing to undo";
    case MenuCommand::Redo:
        return state.can_redo ? nullptr : "nothing to redo";
    case MenuCommand::Duplicate:
    case MenuCommand::Delete:
    case MenuCommand::Rename:
    case MenuCommand::FrameSelected:
        return state.has_selection ? nullptr : "no entity is selected";
    case MenuCommand::Play:
        return !state.playing || state.paused ? nullptr : "Play is already running";
    case MenuCommand::Pause:
        if (!state.playing) {
            return "not playing";
        }
        return state.paused ? "Play is already paused" : nullptr;
    case MenuCommand::Step:
        if (!state.playing) {
            return "not playing";
        }
        return state.paused ? nullptr : "Step runs only while Play is paused";
    case MenuCommand::Stop:
        return state.playing ? nullptr : "not playing";
    case MenuCommand::ToolSelect:
    case MenuCommand::ToolMove:
    case MenuCommand::ToolRotate:
    case MenuCommand::ToolScale:
    case MenuCommand::ToggleLocalAxes:
    case MenuCommand::ToggleSnap:
    case MenuCommand::CreateEmptyEntity:
    case MenuCommand::CreateDirectionalLight:
    case MenuCommand::CreatePointLight:
    case MenuCommand::CreateSpotLight:
    case MenuCommand::CreateTerrain:
    case MenuCommand::CreateVegetation:
    case MenuCommand::CommandPalette:
    case MenuCommand::ToggleAssetsPanel:
    case MenuCommand::ToggleLogPanel:
    case MenuCommand::ViewLit:
    case MenuCommand::ViewUnlit:
    case MenuCommand::ResetLayout:
    case MenuCommand::ToggleShowAllColliders:
    case MenuCommand::ToggleHalfResolution:
    case MenuCommand::QualityLow:
    case MenuCommand::QualityMedium:
    case MenuCommand::QualityHigh:
    case MenuCommand::QualityUltra:
    case MenuCommand::ImportMesh:
    case MenuCommand::ImportEnvironment:
    case MenuCommand::NewScene:
    case MenuCommand::LoadScene:
    case MenuCommand::SaveScene:
    case MenuCommand::SaveSceneAs:
    case MenuCommand::Quit:
    case MenuCommand::SelectAll:
        return nullptr;
    }
    return nullptr;
}

bool command_enabled(MenuCommand command, const MenuState& state) noexcept {
    return command_disabled_reason(command, state) == nullptr;
}

std::optional<scene_renderer::QualityLevel> menu_quality_level(MenuCommand command) noexcept {
    switch (command) {
    case MenuCommand::QualityLow:
        return scene_renderer::QualityLevel::Low;
    case MenuCommand::QualityMedium:
        return scene_renderer::QualityLevel::Medium;
    case MenuCommand::QualityHigh:
        return scene_renderer::QualityLevel::High;
    case MenuCommand::QualityUltra:
        return scene_renderer::QualityLevel::Ultra;
    default:
        return std::nullopt;
    }
}

const char* menu_description(MenuCommand command) noexcept {
    switch (command) {
    case MenuCommand::ImportMesh:
        return "Imports a glTF model into the project and places it in the scene.";
    case MenuCommand::ImportEnvironment:
        return "Imports a Radiance .hdr file as an environment asset of the project.";
    case MenuCommand::NewScene:
        return "Replaces the scene with an empty one; the edit history is cleared.";
    case MenuCommand::LoadScene:
        return "Replaces the scene with a scene file.";
    case MenuCommand::SaveScene:
        return "Saves the scene, and its edited materials, to the scene path.";
    case MenuCommand::SaveSceneAs:
        return "Saves the scene to another file, which becomes the scene path.";
    case MenuCommand::Quit:
        return "Closes the editor.";
    case MenuCommand::Undo:
        return "Undoes the last edit.";
    case MenuCommand::Redo:
        return "Redoes the last undone edit.";
    case MenuCommand::Duplicate:
        return "Duplicates the selected entities and their children.";
    case MenuCommand::Delete:
        return "Deletes the selected entities; their children move up to the parent.";
    case MenuCommand::Rename:
        return "Puts the keyboard in the Name field of the selected entity.";
    case MenuCommand::SelectAll:
        return "Selects every entity of the scene.";
    case MenuCommand::FrameSelected:
        return "Moves the editor camera to frame the selected entities.";
    case MenuCommand::ToolSelect:
        return "The selected entity has no handles: a click only selects.";
    case MenuCommand::ToolMove:
        return "The handles on the selected entity move it.";
    case MenuCommand::ToolRotate:
        return "The handles on the selected entity rotate it.";
    case MenuCommand::ToolScale:
        return "The handles on the selected entity scale it.";
    case MenuCommand::ToggleLocalAxes:
        return "The handles follow the axes of the entity, or of the world.";
    case MenuCommand::ToggleSnap:
        return "Drags of the handles go in steps, or freely.";
    case MenuCommand::CreateEmptyEntity:
        return "Creates an entity under the selection, or a root.";
    case MenuCommand::CreateDirectionalLight:
        return "Creates a directional light under the selection, or a root.";
    case MenuCommand::CreatePointLight:
        return "Creates a point light under the selection, or a root.";
    case MenuCommand::CreateSpotLight:
        return "Creates a spot light under the selection, or a root.";
    case MenuCommand::CreateTerrain:
        return "Creates the scene's terrain (one per scene).";
    case MenuCommand::CreateVegetation:
        return "Creates the scene's vegetation (one per scene).";
    case MenuCommand::CommandPalette:
        return "Finds a command by its words and runs it.";
    case MenuCommand::ToggleAssetsPanel:
        return "Shows or hides the Assets window.";
    case MenuCommand::ToggleLogPanel:
        return "Shows or hides the Log window.";
    case MenuCommand::ViewLit:
        return "Shades the view with the scene's lights, shadows, sky and fog.";
    case MenuCommand::ViewUnlit:
        return "Shades the view flat, without lights: for editing and for slow scenes.";
    case MenuCommand::ResetLayout:
        return "Puts the windows back in their first arrangement.";
    case MenuCommand::ToggleShowAllColliders:
        return "Shows or hides the collider outlines of every entity.";
    case MenuCommand::ToggleHalfResolution:
        return "Renders the views at half of the display's pixels in each direction, or at all of "
               "them, also at the next starts on this machine. A fixed render size ignores it.";
    case MenuCommand::QualityLow:
    case MenuCommand::QualityMedium:
    case MenuCommand::QualityHigh:
    case MenuCommand::QualityUltra:
        return "Renders at this quality from the next frame on, and at the next starts on this "
               "machine.";
    case MenuCommand::Play:
        return "Starts Play, or resumes it while paused.";
    case MenuCommand::Pause:
        return "Pauses Play.";
    case MenuCommand::Step:
        return "Runs one 1/60 s simulation tick while Play is paused.";
    case MenuCommand::Stop:
        return "Stops Play and restores the scene as it was before Play.";
    }
    return "";
}

void register_menu_commands(CommandRegistry& registry, std::function<MenuState()> state,
                            MenuOperations ops) {
    const auto shared_state = std::make_shared<const std::function<MenuState()>>(std::move(state));
    const auto shared_ops = std::make_shared<const MenuOperations>(std::move(ops));
    for (const MenuCommand command : kMenuCommands) {
        CommandSpec spec{.name = command_name(command),
                         .label = menu_label(command),
                         .description = menu_description(command),
                         .arguments = {}};
        if (takes_path(command)) {
            spec.arguments.push_back(CommandArgument{
                .name = "path",
                .type = ArgumentType::Path,
                .required = false,
                .description = "The file (UTF-8); omitted, the OS dialog asks for it."});
        }
        if (drops_work(command)) {
            spec.arguments.push_back(
                CommandArgument{.name = "discard",
                                .type = ArgumentType::Boolean,
                                .required = false,
                                .description = "True drops unsaved changes instead of asking."});
        }
        registry.add(Command{
            .spec = std::move(spec),
            .disabled_reason = [command, shared_state]() -> std::optional<std::string> {
                const char* reason = command_disabled_reason(command, (*shared_state)());
                if (reason == nullptr) {
                    return std::nullopt;
                }
                return std::string(reason);
            },
            .execute =
                [command, shared_ops](const nlohmann::json& arguments) {
                    return execute(command, arguments, *shared_ops);
                },
        });
    }
}

const char* menu_label(MenuCommand command) noexcept {
    switch (command) {
    case MenuCommand::ImportMesh:
        return "Import Mesh...";
    case MenuCommand::ImportEnvironment:
        return "Import Environment...";
    case MenuCommand::NewScene:
        return "New Scene";
    case MenuCommand::LoadScene:
        return "Load Scene...";
    case MenuCommand::SaveScene:
        return "Save Scene";
    case MenuCommand::SaveSceneAs:
        return "Save Scene As...";
    case MenuCommand::Quit:
        return "Quit";
    case MenuCommand::Undo:
        return "Undo";
    case MenuCommand::Redo:
        return "Redo";
    case MenuCommand::Duplicate:
        return "Duplicate";
    case MenuCommand::Delete:
        return "Delete";
    case MenuCommand::Rename:
        return "Rename";
    case MenuCommand::SelectAll:
        return "Select All";
    case MenuCommand::FrameSelected:
        return "Frame Selected";
    case MenuCommand::ToolSelect:
        return "Select";
    case MenuCommand::ToolMove:
        return "Move";
    case MenuCommand::ToolRotate:
        return "Rotate";
    case MenuCommand::ToolScale:
        return "Scale";
    case MenuCommand::ToggleLocalAxes:
        return "Local Axes";
    case MenuCommand::ToggleSnap:
        return "Snap";
    case MenuCommand::CreateEmptyEntity:
        return "Empty Entity";
    case MenuCommand::CreateDirectionalLight:
        return "Directional Light";
    case MenuCommand::CreatePointLight:
        return "Point Light";
    case MenuCommand::CreateSpotLight:
        return "Spot Light";
    case MenuCommand::CreateTerrain:
        return "Terrain";
    case MenuCommand::CreateVegetation:
        return "Vegetation";
    case MenuCommand::CommandPalette:
        return "Command Palette...";
    case MenuCommand::ToggleAssetsPanel:
        return "Assets";
    case MenuCommand::ToggleLogPanel:
        return "Log";
    case MenuCommand::ViewLit:
        return "Lit";
    case MenuCommand::ViewUnlit:
        return "Unlit";
    case MenuCommand::ResetLayout:
        return "Reset Layout";
    case MenuCommand::ToggleShowAllColliders:
        return "Show All Colliders";
    case MenuCommand::ToggleHalfResolution:
        return "Half Resolution";
    case MenuCommand::QualityLow:
        return "Low";
    case MenuCommand::QualityMedium:
        return "Medium";
    case MenuCommand::QualityHigh:
        return "High";
    case MenuCommand::QualityUltra:
        return "Ultra";
    case MenuCommand::Play:
        return "Play";
    case MenuCommand::Pause:
        return "Pause";
    case MenuCommand::Step:
        return "Step";
    case MenuCommand::Stop:
        return "Stop";
    }
    return "";
}

EditorMode editor_mode(const MenuState& state) noexcept {
    if (!state.playing) {
        return EditorMode::Edit;
    }
    return state.paused ? EditorMode::Paused : EditorMode::Playing;
}

const char* editor_mode_label(EditorMode mode) noexcept {
    switch (mode) {
    case EditorMode::Playing:
        return "PLAYING";
    case EditorMode::Paused:
        return "PAUSED";
    case EditorMode::Edit:
        return nullptr;
    }
    return nullptr;
}

} // namespace aurore::editor
