#pragma once

// The editor application (0041:T002, ADR-0040 Decision 6): the state and frame steps that main()
// held as locals and lambdas. Members are declared in the order main() created them, so they are
// built and destroyed in the same order; run() drives the frame loop and the explicit teardown.

#include <aurore/core/asset_id.hpp>
#include <aurore/core/camera.hpp>
#include <aurore/materials/material_instance.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/render_graph/transient_pool.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/world/components.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "animation_preview.hpp"
#include "animator_authoring.hpp"
#include "asset_browser_panel.hpp"
#include "asset_preview.hpp"
#include "automation_commands.hpp"
#include "character_animation.hpp"
#include "command_palette.hpp"
#include "command_registry.hpp"
#include "display_world.hpp"
#include "edit_history.hpp"
#include "environment_state.hpp"
#include "frame_options.hpp"
#include "imgui_platform.hpp"
#include "input_panel.hpp"
#include "inspector_panel.hpp"
#include "light_feed.hpp"
#include "light_marker.hpp"
#include "log_panel.hpp"
#include "material_authoring.hpp"
#include "menu_bar.hpp"
#include "play_input.hpp"
#include "play_session.hpp"
#include "scenario.hpp"
#include "scene_assets.hpp"
#include "scene_clock.hpp"
#include "scene_draws.hpp"
#include "selection_state.hpp"
#include "terrain_authoring.hpp"
#include "terrain_feed.hpp"
#include "terrain_sculpt.hpp"
#include "tool_state.hpp"
#include "ui/ui_renderer.hpp"
#include "unsaved_work.hpp"
#include "user_settings.hpp"
#include "vegetation_authoring.hpp"
#include "vegetation_feed.hpp"
#include "view_camera.hpp"
#include "viewport_panel.hpp"

namespace aurore::editor {

class AutomationPipe;

// A start-up failure that has already been logged; main() exits with code 1.
class EditorStartupError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// What the command line asks of the session (editor_args.hpp, 0041:T004).
struct EditorOptions {
    // Opened at start instead of the demo scene; a scene that cannot be loaded ends the session
    // with exit code 1.
    std::optional<std::filesystem::path> scene;
    std::optional<Scenario> scenario;
    bool automation = true;
    FrameOptions frames;
    SceneClock::Now now = SceneClock::Steady::now;
};

class EditorApp {
public:
    // Opens the window, the device and the project, and builds the editor state. Throws
    // EditorStartupError (already logged) when the project, the renderer, the default texture or
    // the asset previews cannot be created.
    EditorApp(assets::Project project, EditorOptions options);
    ~EditorApp();
    EditorApp(const EditorApp&) = delete;
    EditorApp& operator=(const EditorApp&) = delete;
    EditorApp(EditorApp&&) = delete;
    EditorApp& operator=(EditorApp&&) = delete;

    // Loads the --scene file (a failure tears the editor down and returns 1), runs the frame loop
    // until the window closes, then tears the editor down. Returns the exit code.
    int run();

private:
    // Start-up steps, in member order.
    bool open_project();
    bool initialize_imgui();
    rhi::BufferHandle create_cube_buffer(rhi::BufferUsage usage, const void* data,
                                         std::size_t size);
    void register_marker_mesh(core::AssetId id, const MarkerGeometry& geometry);
    bool register_builtin_meshes();
    std::optional<core::AssetId> find_demo_sphere();
    void build_demo_scene();
    MenuOperations make_menu_operations();
    // This machine's settings: the resolution of the views, and the quality or the device's
    // default. A scenario keeps High, which the golden images are made with, and neither reads nor
    // writes the user's settings.
    void apply_user_settings();
    void replace_older_layout();
    void apply_half_resolution();
    void keep_user_settings();
    // Gives the quality level's asset budget to the residency manager.
    void apply_asset_budget();
    void log_loaded_scene();
    CommandResult set_quality_action(scene_renderer::QualityLevel level);

    // The frame and the teardown.
    bool frame(float wall_delta, const ScenarioFrame* step = nullptr);
    bool replay_frame(std::size_t index);
    void shutdown();
    // The user asked the window to close: Quit runs, which may ask first.
    void handle_close_request();
    // The title of the window, and the question while one is open.
    void show_unsaved_work();
    [[nodiscard]] bool unsaved_work() const;

    // The command layer (0041:T003): every menu item, shortcut and panel button runs a registry
    // command; its result reaches the one status line.
    CommandResult run_command(std::string_view name,
                              const nlohmann::json& arguments = nlohmann::json::object());
    void report(const CommandResult& result);
    std::optional<std::string> play_refusal_for(MenuCommand command);

    // The operations the commands run (ADR-0019 section 4), each returning its result.
    EditHistory& active_history();
    void block_imgui_input(bool blocked);
    void release_capture(CaptureRelease reason);
    void invalidate_all_picking();
    CommandResult save_scene_to(const std::filesystem::path& path);
    void rebuild_play_terrain();
    void resnap_after(std::uint64_t pushes_before);
    void finish_stroke();
    CommandResult load_scene_from(const std::filesystem::path& path);
    CommandResult new_scene_action();
    CommandResult undo_action();
    CommandResult redo_action();
    CommandResult duplicate_action();
    CommandResult delete_action();
    CommandResult rename_action();
    CommandResult select_all_action();
    CommandResult create_empty_action();
    CommandResult create_light_action(world::LightType type);
    CommandResult create_terrain_action();
    CommandResult create_vegetation_action();
    CommandResult frame_action();
    std::filesystem::path scene_dialog_folder() const;
    CommandResult import_environment_from(const std::filesystem::path& path);
    CommandResult import_mesh_from(const std::filesystem::path& path);
    void handle_asset_drop(const AssetDropRequest& drop);
    CommandResult play_action();
    CommandResult stop_action();
    CommandResult step_action();
    MenuState current_menu_state();

    // The project, the window, the device and the renderer.
    assets::Project project_;
    std::optional<std::filesystem::path> startup_scene_;
    std::optional<Scenario> scenario_;
    platform::Application app_;
    std::unique_ptr<rhi::Device> device_;
    assets::AssetDatabase database_;
    residency::ResidencyManager residency_;
    SceneAssets scene_assets_;
    bool scene_loading_ = false; // until log_loaded_scene reports it
    bool project_opened_;
    std::unique_ptr<scene_renderer::SceneRenderer> renderer_;
    // The transient images of the views' and the previews' frame graphs.
    std::unique_ptr<render_graph::TransientPool> transients_;
    // The default shading inputs of every editor draw without a material reference, the error
    // material of an unresolved MaterialRef and the procedural grass's material.
    rhi::Texture white_texture_;
    materials::MaterialInstance default_material_;
    DrawMaterial draw_material_;
    materials::MaterialInstance error_material_;
    DrawMaterial error_draw_material_;
    materials::MaterialInstance grass_material_;
    DrawMaterial grass_draw_material_;
    // ImGui: the platform bridge's input block and the bridge itself, the renderer over the RHI
    // (both set by initialize_imgui, so declared before imgui_initialized_), and whether the
    // default arrangement is to be applied at the next frame.
    bool imgui_input_blocked_ = false;
    std::unique_ptr<ImGuiPlatform> imgui_platform_;
    std::unique_ptr<ui::UiRenderer> ui_renderer_;
    bool apply_initial_layout_ = false;
    bool imgui_initialized_;
    // The built-in cube and the session-only marker and preview meshes.
    rhi::BufferHandle vertex_buffer_;
    rhi::BufferHandle attribute_buffer_;
    rhi::BufferHandle index_buffer_;
    std::vector<rhi::BufferHandle> marker_buffers_;
    bool builtin_meshes_registered_;
    std::optional<core::AssetId> sphere_mesh_;
    // The scene, its selection, its history and the authoring state.
    std::unique_ptr<scene_io::Scene> editor_scene_;
    SelectionState selection_;
    EditHistory edit_history_;
    AssetMaterialApplier material_applier_;
    MaterialInspectorContext material_context_;
    TerrainToolState terrain_tool_;
    std::vector<core::Vec3> terrain_brush_ring_;
    PlantToolState plant_tool_;
    AnimationPreview animation_preview_;
    // It, brought up to the selection, the scene and the clock of now.
    [[nodiscard]] AnimationPreview& current_animation_preview();
    // The skinned models now, in Play and outside it.
    [[nodiscard]] std::vector<PosedModel> current_poses();
    MissingClips missing_clips_;
    ToolState tools_;
    EnvironmentState environment_state_;
    PlaySession play_session_;
    bool reset_fog_history_ = true;
    bool restart_particles_ = true; // with the next frame: the scene is another
    // An edit of these drops the histories of the fog and the clouds.
    std::optional<world::CloudSettings> last_clouds_;
    std::optional<world::FogSettings> last_fog_;
    std::optional<world::Weather> last_weather_;
    SceneClock scene_clock_;
    PlayMouseCapture play_capture_;
    InputPanelModel input_panel_model_;
    // The view and what the renderer consumes each frame.
    std::unique_ptr<ViewportPanel> view_panel_;
    std::vector<scene_renderer::Draw> draw_list_;
    std::vector<scene_renderer::SkinnedMesh> skinned_meshes_;
    DisplayWorld display_world_;
    std::uint32_t last_skipped_draws_ = 0;
    LightFeed light_feed_;
    std::string last_light_warning_;
    TerrainFeed terrain_feed_;
    VegetationFeed vegetation_feed_;
    scene_renderer::GrassTrail grass_trail_;
    TerrainTextureResolver terrain_textures_;
    core::Camera camera_{};
    OrbitCameraState orbit_state_{};
    CommandPalette palette_;
    UnsavedPrompt unsaved_prompt_;
    std::string title_;
    bool scene_has_file_ = false; // scene_path_ was loaded or saved
    bool automated_ = false;      // the running command has no user to ask
    bool quitting_ = false;
    ViewCamera view_control_;
    // The file Save Scene writes, and the status line's outcome of the last command.
    std::filesystem::path scene_path_;
    std::string status_;
    bool status_failed_ = false;
    // The Assets and Log windows, the collider-outline toggle and the asset previews.
    AssetBrowserPanel asset_browser_panel_;
    bool assets_panel_open_ = true;
    LogPanel log_panel_;
    bool log_panel_open_ = true;
    bool show_all_colliders_ = false;
    scene_renderer::QualityLevel quality_ = scene_renderer::QualityLevel::High;
    std::optional<std::filesystem::path> user_settings_path_; // none: nothing is kept
    UserSettings user_settings_;                              // as kept, or to be kept
    std::unique_ptr<AssetPreview> asset_preview_;
    // The editor's commands (built last: they call into everything above).
    CommandRegistry commands_;
    std::unique_ptr<AutomationPipe> automation_;
    // Last frame's window size and mouse position.
    int last_width_ = 0;
    int last_height_ = 0;
    float last_mouse_x_ = 0.0F;
    float last_mouse_y_ = 0.0F;
};

} // namespace aurore::editor
