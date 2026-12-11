#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace aurore::editor {

// The File/Edit main menu bar (ADR-0019 section 4, ADR-0010 amendment). This header is the
// command layer: which commands exist, when each is enabled, and how a command reaches the
// editor's existing operations. It has no ImGui dependency, so it is CPU-tested; the ImGui
// drawing is `draw_main_menu_bar` (menu_bar_draw.cpp).
//
// The menu invents no behavior. Every command is routed to the same operation the existing
// button or shortcut already runs (EditHistory undo/redo/duplicate, frame_entity, the Scene
// panel's save/load, the window close request): Main hands the same callables to both.
// Import Mesh... (0020:T003a) opens the OS dialog and hands the chosen file to the import.
enum class MenuCommand : std::uint8_t {
    ImportMesh,
    // File > Import Environment... (0028:T000): the OS dialog for a Radiance .hdr and the import.
    ImportEnvironment,
    LoadScene,
    SaveScene,
    SaveSceneAs,
    Quit,
    Undo,
    Redo,
    Duplicate,
    FrameSelected,
    CreateEmptyEntity,
    CreateDirectionalLight,
    CreatePointLight,
    // Create > Terrain (0037:T003, ADR-0035 section 4): a root entity with a generated terrain.
    CreateTerrain,
    // Create > Vegetation (0038:T004, ADR-0037 section 7): a root entity with an empty vegetation.
    CreateVegetation,
    // View > Assets: shows or hides the dockable Assets window (0023:T001).
    ToggleAssetsPanel,
    // View > Show All Colliders: session-only toggle of the collider outlines of every entity
    // (0026:T003a, ADR-0025 section 8); the selected entity's outline is always drawn.
    ToggleShowAllColliders,
    // The Play menu and the bar's Play controls (ADR-0026 section 5). Play starts Play from edit
    // mode and resumes while paused; Pause holds the simulation; Step (while paused) runs one
    // 1/60 s tick; Stop restores the authored scene.
    Play,
    Pause,
    Step,
    Stop,
};

// The editor facts that decide whether a command can run right now. Plain values captured by
// Main each frame; nothing here refers into the Scene.
struct MenuState {
    bool can_undo = false;
    bool can_redo = false;
    bool has_selection = false;
    // The Assets window is currently shown (the View > Assets check mark).
    bool assets_panel_open = false;
    // "Show All Colliders" is on (the View check mark).
    bool show_all_colliders = false;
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

// Ctrl+P toggles Play and Stop: Stop while playing (paused included), Play otherwise.
[[nodiscard]] MenuCommand play_toggle_command(const MenuState& state) noexcept;

// Escape stops Play while playing and closes the editor in edit mode (ADR-0026 section 5,
// amending ADR-0018 section 1 for Play only).
[[nodiscard]] MenuCommand escape_command(const MenuState& state) noexcept;

[[nodiscard]] bool command_enabled(MenuCommand command, const MenuState& state) noexcept;

// Item label and shortcut hint (the hint is display only; the shortcut handlers stay in Main).
// Empty string: no hint.
[[nodiscard]] const char* menu_label(MenuCommand command) noexcept;
[[nodiscard]] const char* menu_shortcut(MenuCommand command) noexcept;

// What a command calls. Main fills every member; nothing is owned here. The two `choose_*`
// callables show the OS dialogs and return nullopt on cancel (or on a dialog failure, which the
// platform layer already logged).
struct MenuOperations {
    std::function<std::optional<std::filesystem::path>()> choose_mesh_to_import;
    std::function<void(const std::filesystem::path&)> import_mesh;
    std::function<std::optional<std::filesystem::path>()> choose_environment_to_import;
    std::function<void(const std::filesystem::path&)> import_environment;
    std::function<std::optional<std::filesystem::path>()> choose_scene_to_open;
    std::function<std::optional<std::filesystem::path>()> choose_scene_to_save;
    std::function<std::filesystem::path()> current_scene_path;
    std::function<void(const std::filesystem::path&)> load_scene;
    std::function<void(const std::filesystem::path&)> save_scene;
    std::function<void()> quit;
    std::function<void()> undo;
    std::function<void()> redo;
    std::function<void()> duplicate;
    std::function<void()> frame_selected;
    // Create > Empty Entity / Directional Light / Point Light: the same operations as the
    // Hierarchy panel's buttons (a child of the selection, or a root; one undoable entry).
    std::function<void()> create_empty_entity;
    std::function<void()> create_directional_light;
    std::function<void()> create_point_light;
    // Create > Terrain: a new root terrain entity (editor::create_terrain_entity, one undoable
    // entry); the operation itself refuses a second terrain and terrain creation in Play.
    std::function<void()> create_terrain;
    // Create > Vegetation: a new root vegetation entity (editor::create_vegetation_entity, one
    // undoable entry); the operation itself refuses a second vegetation and its creation in Play.
    std::function<void()> create_vegetation;
    // View > Assets: the same toggle the window's own close button flips.
    std::function<void()> toggle_assets_panel;
    // View > Show All Colliders: flips the session-only flag (never persisted).
    std::function<void()> toggle_show_all_colliders;
    // The Play controls: the editor's PlaySession (start or resume, pause, one tick, stop).
    std::function<void()> play;
    std::function<void()> pause;
    std::function<void()> step;
    std::function<void()> stop;
};

// Runs `command` when it is enabled for `state`. Returns true when an operation ran. A disabled
// command, or a dialog the user cancelled, runs nothing and returns false.
bool execute_menu_command(MenuCommand command, const MenuState& state, const MenuOperations& ops);

// The scene path field is UTF-8 text (ImGui) while the file APIs take paths: converting through
// the ANSI code page (path(const char*)) would corrupt non-ASCII names a dialog returns.
[[nodiscard]] std::filesystem::path scene_path_from_text(std::string_view utf8);
[[nodiscard]] std::string scene_path_to_text(const std::filesystem::path& path);

// Draws the main menu bar (File, Edit, Create, View, Play, then the Play/Pause/Step/Stop controls
// and the mode label on the bar itself) and returns the command the user activated
// this frame. Call once per frame after ImGui::NewFrame() and before the dockspace, so the dock
// layout's work area already excludes the bar. Items are disabled per `command_enabled`.
[[nodiscard]] std::optional<MenuCommand> draw_main_menu_bar(const MenuState& state);

} // namespace aurore::editor
