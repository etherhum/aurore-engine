#pragma once

#include <aurore/core/utf8.hpp>
#include <aurore/scene_renderer/quality.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "command_registry.hpp"
#include "kit/gizmo.hpp"

namespace aurore::editor {

// The File/Edit main menu bar (ADR-0019 section 4, ADR-0010 amendment). This header is the
// command layer: which commands exist, when each is enabled, and how a command reaches the
// editor's existing operations. It has no ImGui dependency, so it is CPU-tested; the ImGui
// drawing is `draw_main_menu_bar` (menu_bar_draw.cpp).
//
// The menu invents no behavior. Every command is routed to the same operation the existing
// button or shortcut already runs (EditHistory undo/redo/duplicate, frame_entity, the Scene
// save and load, the window close request): Main hands the same callables to both.
// Import Mesh... (0020:T003a) opens the OS dialog and hands the chosen file to the import.
enum class MenuCommand : std::uint8_t {
    ImportMesh,
    // File > Import Environment... (0028:T000): the OS dialog for a Radiance .hdr and the import.
    ImportEnvironment,
    // File > New Scene (0041:T004): replaces the scene with an empty one, like a load (the history
    // is cleared and the selection dropped); refused in Play.
    NewScene,
    LoadScene,
    SaveScene,
    SaveSceneAs,
    Quit,
    Undo,
    Redo,
    Duplicate,
    // Edit > Delete: the selected entity; its children move up to its parent.
    Delete,
    // Edit > Rename: the Inspector's Name field takes the keyboard.
    Rename,
    SelectAll,
    FrameSelected,
    // What the handles on the selected entity do; Select shows none.
    ToolSelect,
    ToolMove,
    ToolRotate,
    ToolScale,
    // The handles follow the entity's own axes, or the world's; drags go in steps.
    ToggleLocalAxes,
    ToggleSnap,
    CreateEmptyEntity,
    CreateDirectionalLight,
    CreatePointLight,
    CreateSpotLight,
    // Create > Terrain (0037:T003, ADR-0035 section 4): a root entity with a generated terrain.
    CreateTerrain,
    // Create > Vegetation (0038:T004, ADR-0037 section 7): a root entity with an empty vegetation.
    CreateVegetation,
    // View > Command Palette... (0051:T011): finds and runs the commands of the registry.
    CommandPalette,
    // View > Assets: shows or hides the dockable Assets window (0023:T001).
    ToggleAssetsPanel,
    // View > Log: shows or hides the Log window (0051:T004).
    ToggleLogPanel,
    // How the 3D view shades (0051:T004): with the scene's lights, or flat. Lit at each start.
    ViewLit,
    ViewUnlit,
    // View > Reset Layout: the windows back in their first arrangement (0051:T004).
    ResetLayout,
    // View > Show All Colliders: session-only toggle of the collider outlines of every entity
    // (0026:T003a, ADR-0025 section 8); the selected entity's outline is always drawn.
    ToggleShowAllColliders,
    // View > Half Resolution: the views render half of the display's pixels in each direction
    // (0049:T003, ADR-0052 Decision 4), kept for this machine.
    ToggleHalfResolution,
    // View > Quality (0045:T007): the renderer's quality profile, kept for this machine.
    QualityLow,
    QualityMedium,
    QualityHigh,
    QualityUltra,
    // The Play menu and the bar's Play controls (ADR-0026 section 5). Play starts Play from edit
    // mode and resumes while paused; Pause holds the simulation; Step (while paused) runs one
    // 1/60 s tick; Stop restores the authored scene.
    Play,
    Pause,
    Step,
    Stop,
};

// The command registry name of each menu command (0041:T003): "file.import_mesh",
// "edit.undo", "create.point_light", "view.toggle_assets_panel", "play.stop"... Stable: the
// automation endpoint and scenarios (M41) call commands by these names.
[[nodiscard]] const char* command_name(MenuCommand command) noexcept;
[[nodiscard]] std::optional<MenuCommand> menu_command_named(std::string_view name) noexcept;

// The editor facts that decide whether a command can run right now. Plain values captured by
// Main each frame; nothing here refers into the Scene.
struct MenuState {
    bool can_undo = false;
    bool can_redo = false;
    bool has_selection = false;
    // The Assets window is currently shown (the View > Assets check mark).
    bool assets_panel_open = false;
    bool log_panel_open = false;
    // The view is lit (the View > Lit and Unlit check marks, the view's toolbar).
    bool lit = true;
    // "Show All Colliders" is on (the View check mark).
    bool show_all_colliders = false;
    // The views render at half resolution (the View check mark).
    bool half_resolution = false;
    // The renderer's level (the View > Quality check mark).
    scene_renderer::QualityLevel quality = scene_renderer::QualityLevel::High;
    kit::GizmoTool tool = kit::GizmoTool::Move;
    bool local_axes = false;
    bool snap = false;
    // A gizmo drag owns the pointer and an edit interaction is open: nothing that replaces,
    // saves or replays the scene may run until it ends (the shortcuts are gated the same way,
    // ADR-0018 section 3). Quit is always available.
    bool gizmo_active = false;
    // Play mode (ADR-0026): playing, and paused while playing.
    bool playing = false;
    bool paused = false;
};

// What the editor is doing, for the views' mode indication (ADR-0026 section 5).
enum class EditorMode : std::uint8_t { Edit, Playing, Paused };

[[nodiscard]] EditorMode editor_mode(const MenuState& state) noexcept;

// "PLAYING" / "PAUSED"; nullptr in edit mode (no indication).
[[nodiscard]] const char* editor_mode_label(EditorMode mode) noexcept;

// Why `command` cannot run in `state` ("nothing to undo", "a gizmo drag owns the input"...);
// nullptr when it can.
[[nodiscard]] const char* command_disabled_reason(MenuCommand command,
                                                  const MenuState& state) noexcept;
[[nodiscard]] bool command_enabled(MenuCommand command, const MenuState& state) noexcept;

// The text of its menu item; its keys are in keymap.hpp.
[[nodiscard]] const char* menu_label(MenuCommand command) noexcept;
// One line on what the command does, for the registry's listing.
[[nodiscard]] const char* menu_description(MenuCommand command) noexcept;

// The level a View > Quality command sets; nullopt for any other command.
[[nodiscard]] std::optional<scene_renderer::QualityLevel>
menu_quality_level(MenuCommand command) noexcept;

// What a command calls. The editor fills every member; nothing is owned here. Each operation
// returns the command's result (0041:T003). The `choose_*` callables show the OS dialogs and
// return nullopt on cancel (or on a dialog failure, which the platform layer already logged).
struct MenuOperations {
    // Why the editor refuses `command` now beyond MenuState (Play refuses scene files, imports
    // and terrain or vegetation creation, ADR-0026 section 3); nullopt when it does not. Asked
    // before any dialog opens. Empty: never refused.
    std::function<std::optional<std::string>(MenuCommand)> refusal;
    // Whether Quit, New Scene or Load Scene would lose work now. Empty: never.
    std::function<bool()> unsaved;
    // Asks the user; the command runs again, with `discard` or after a save, on the answer.
    std::function<void(MenuCommand, const nlohmann::json& arguments)> ask_unsaved;
    // Whether a user is there to answer: false for a command that automation or a scenario runs,
    // which then never waits for a question or a file dialog. Empty: true.
    std::function<bool()> interactive;
    std::function<std::optional<std::filesystem::path>()> choose_mesh_to_import;
    std::function<CommandResult(const std::filesystem::path&)> import_mesh;
    std::function<std::optional<std::filesystem::path>()> choose_environment_to_import;
    std::function<CommandResult(const std::filesystem::path&)> import_environment;
    std::function<CommandResult()> new_scene;
    std::function<std::optional<std::filesystem::path>()> choose_scene_to_open;
    std::function<std::optional<std::filesystem::path>()> choose_scene_to_save;
    std::function<std::filesystem::path()> current_scene_path;
    std::function<CommandResult(const std::filesystem::path&)> load_scene;
    std::function<CommandResult(const std::filesystem::path&)> save_scene;
    std::function<CommandResult()> quit;
    std::function<CommandResult()> undo;
    std::function<CommandResult()> redo;
    std::function<CommandResult()> duplicate;
    std::function<CommandResult()> delete_selected;
    std::function<CommandResult()> rename;
    std::function<CommandResult()> select_all;
    std::function<CommandResult()> frame_selected;
    std::function<CommandResult(kit::GizmoTool)> set_tool;
    std::function<CommandResult()> toggle_local_axes;
    std::function<CommandResult()> toggle_snap;
    // Create > Empty Entity / Directional, Point or Spot Light: the same operations as the
    // Hierarchy panel's buttons (a child of the selection, or a root; one undoable entry).
    std::function<CommandResult()> create_empty_entity;
    std::function<CommandResult()> create_directional_light;
    std::function<CommandResult()> create_point_light;
    std::function<CommandResult()> create_spot_light;
    // Create > Terrain: a new root terrain entity (editor::create_terrain_entity, one undoable
    // entry); the operation itself refuses a second terrain.
    std::function<CommandResult()> create_terrain;
    // Create > Vegetation: a new root vegetation entity (editor::create_vegetation_entity, one
    // undoable entry); the operation itself refuses a second vegetation.
    std::function<CommandResult()> create_vegetation;
    std::function<CommandResult()> open_palette;
    // View > Assets: the same toggle the window's own close button flips.
    std::function<CommandResult()> toggle_assets_panel;
    std::function<CommandResult()> toggle_log_panel;
    std::function<CommandResult(bool lit)> set_lit;
    std::function<CommandResult()> reset_layout;
    // View > Show All Colliders: flips the session-only flag (never persisted).
    std::function<CommandResult()> toggle_show_all_colliders;
    // View > Half Resolution: from the next frame on.
    std::function<CommandResult()> toggle_half_resolution;
    // View > Quality: from the next frame on; a level the device refuses changes nothing.
    std::function<CommandResult(scene_renderer::QualityLevel)> set_quality;
    // The Play controls: the editor's PlaySession (start or resume, pause, one tick, stop).
    std::function<CommandResult()> play;
    std::function<CommandResult()> pause;
    std::function<CommandResult()> step;
    std::function<CommandResult()> stop;
};

// Registers every MenuCommand in `registry` under command_name(), with menu_label() as its label
// (0041:T003). `state` is read each time a command is checked or run, so a command is enabled
// exactly when command_enabled() says; a disabled command returns Refused with
// command_disabled_reason() and runs nothing, not even a dialog. Import Mesh, Import
// Environment, Load Scene and Save Scene As take an optional "path" argument (UTF-8): given, it
// replaces the dialog; omitted, the dialog asks and a closed dialog returns Cancelled. Quit, New
// Scene and Load Scene take an optional "discard" argument: true drops unsaved work. Without it
// the user is asked, and a command without a user is Refused.
void register_menu_commands(CommandRegistry& registry, std::function<MenuState()> state,
                            MenuOperations ops);

// Draws the main menu bar (File, Edit, Create, View, Play) and returns the command the user
// activated this frame. Call once per frame after kit::begin_frame() and before the dockspace, so
// the dock layout's work area already excludes the bar. Items are disabled per `command_enabled`.
[[nodiscard]] std::optional<MenuCommand> draw_main_menu_bar(const MenuState& state);

} // namespace aurore::editor
