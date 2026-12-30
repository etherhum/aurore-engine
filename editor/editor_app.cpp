// The editor's direct opaque viewport pass writes color and full Entity IDs
// together (ADR-0017). Viewport metadata is published only after actual frame
// submission; an admitted image-local left click reads those pixels before the
// next overwrite and applies the result to the one shared SelectionState.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "editor_app.hpp"

#include <aurore/core/camera.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/core/utf8.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/materials/material_instance.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/platform/file_dialog.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/scene_io/scene.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>
#include <aurore/world/components.hpp>
#include <aurore/world/terrain.hpp>
#include <aurore/world/time_of_day.hpp>
#include <aurore/world/vegetation.hpp>
#include <aurore/world/world_transform.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "asset_browser_panel.hpp"
#include "asset_import.hpp"
#include "asset_preview.hpp"
#include "asset_resolution.hpp"
#include "automation_pipe.hpp"
#include "builtin_assets.hpp"
#include "builtin_cube.hpp"
#include "demo_color.hpp"
#include "demo_scene.hpp"
#include "display_world.hpp"
#include "dock_layout.hpp"
#include "dock_settings.hpp"
#include "edit_history.hpp"
#include "editor_args.hpp"
#include "entity_commands.hpp"
#include "entity_name.hpp"
#include "entity_ops.hpp"
#include "environment_authoring.hpp"
#include "environment_import.hpp"
#include "environment_state.hpp"
#include "frame_selection.hpp"
#include "hierarchy_panel.hpp"
#include "imgui_platform.hpp"
#include "input_panel.hpp"
#include "inspector_panel.hpp"
#include "keymap.hpp"
#include "keys.hpp"
#include "kit/frame.hpp"
#include "kit/gizmo.hpp"
#include "kit/input.hpp"
#include "kit/menus.hpp"
#include "kit/style.hpp"
#include "light_feed.hpp"
#include "light_marker.hpp"
#include "material_authoring.hpp"
#include "menu_bar.hpp"
#include "particle_authoring.hpp"
#include "placement.hpp"
#include "play_input.hpp"
#include "play_session.hpp"
#include "preview_geometry.hpp"
#include "project_files.hpp"
#include "scene_assets.hpp"
#include "scene_draws.hpp"
#include "selection_state.hpp"
#include "session_commands.hpp"
#include "status_line.hpp"
#include "terrain_authoring.hpp"
#include "terrain_feed.hpp"
#include "terrain_sculpt.hpp"
#include "time_authoring.hpp"
#include "user_settings.hpp"
#include "vegetation_authoring.hpp"
#include "vegetation_feed.hpp"
#include "view_toolbar.hpp"
#include "viewport_panel.hpp"
#include "viewport_pick.hpp"
#include "weather_authoring.hpp"

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;
namespace core = aurore::core;
namespace ecs = aurore::ecs;
namespace world = aurore::world;
namespace scene_io = aurore::scene_io;
namespace editor = aurore::editor;
namespace platform = aurore::platform;
namespace assets = aurore::assets;
namespace scene_renderer = aurore::scene_renderer;

namespace aurore::editor {

namespace {

constexpr const char* kLayoutFile = "imgui.ini"; // in the working directory

// Zoom limits, shared by the scroll-wheel zoom and by Frame Selected so a framing result never
// leaves the range the existing controls allow.
constexpr float kMinOrbitDistance = kOrbitMinDistance;
constexpr float kMaxOrbitDistance = kOrbitMaxDistance; // ADR-0036 section 5

// Scene files are chosen through the OS dialogs (ADR-0019 section 4). A dialog opens in the folder
// of the current scene path; when that is the project's default scene folder it is created first (a
// fresh project has none, and the dialog would otherwise fall back to an unrelated folder).
const std::array<platform::FileFilter, 2> scene_file_filters = {
    platform::FileFilter{.name = "Scene files", .pattern = "*.json"},
    platform::FileFilter{.name = "All files", .pattern = "*.*"}};
// File > Import Mesh... (ADR-0019 section 5): the OS dialog starts in the project's Assets
// folder; the one-line result (success or the cause of a refusal) shows in the status line.
const std::array<platform::FileFilter, 2> mesh_file_filters = {
    platform::FileFilter{.name = "glTF models", .pattern = "*.glb;*.gltf"},
    platform::FileFilter{.name = "All files", .pattern = "*.*"}};
// The texture slots of the Inspector's Material entry (ADR-0021 section 9): PNG and JPEG.
const std::array<platform::FileFilter, 2> texture_file_filters = {
    platform::FileFilter{.name = "PNG and JPEG images", .pattern = "*.png;*.jpg;*.jpeg"},
    platform::FileFilter{.name = "All files", .pattern = "*.*"}};
// The Terrain entry's Import Height Map (0037:T003, ADR-0035 section 4): a 16-bit greyscale PNG
// or a raw little-endian .r16.
const std::array<platform::FileFilter, 2> height_map_file_filters = {
    platform::FileFilter{.name = "Height maps (16-bit PNG, R16)", .pattern = "*.png;*.r16"},
    platform::FileFilter{.name = "All files", .pattern = "*.*"}};
// File > Import Environment... (0028:T000): a Radiance .hdr, registered as an environment
// asset; the Inspector's combo and the Assets window list it on the next frame.
const std::array<platform::FileFilter, 2> environment_file_filters = {
    platform::FileFilter{.name = "Radiance HDR images", .pattern = "*.hdr"},
    platform::FileFilter{.name = "All files", .pattern = "*.*"}};

// The default shading inputs (ADR-0020 section 4, ADR-0021 section 6): roughness/metallic of a
// mid-rough dielectric, close to lighting_demo's 0.45/0.
materials::MaterialParams default_material_params() {
    constexpr float kDefaultRoughness = 0.5F;
    constexpr float kDefaultMetallic = 0.0F;
    materials::MaterialParams params{};
    params.roughness = kDefaultRoughness;
    params.metallic = kDefaultMetallic;
    return params;
}

// The error material of an unresolved MaterialRef (ADR-0021 section 6): an opaque magenta,
// rough dielectric created once, so the geometry stays visible and pickable; the reference
// itself is kept and saved unchanged.
materials::MaterialParams error_material_params() {
    materials::MaterialParams params{};
    params.albedo[0] = 1.0F;
    params.albedo[1] = 0.0F;
    params.albedo[2] = 1.0F;
    params.roughness = 0.8F;
    params.metallic = 0.0F;
    return params;
}

// The procedural grass's material (0038:T003b): a rough green dielectric that lets the sun
// through like the leaves; each blade tints it with its colour variation.
materials::MaterialParams grass_material_params() {
    materials::MaterialParams params{};
    params.albedo[0] = 0.22F;
    params.albedo[1] = 0.42F;
    params.albedo[2] = 0.10F;
    params.roughness = 0.85F;
    params.metallic = 0.0F;
    params.flags = materials::kMaterialFlagTranslucency;
    params.translucency = 0.35F;
    return params;
}

platform::WindowDesc editor_window_desc(bool hidden) {
    WindowDesc win_desc;
    win_desc.hidden = hidden;
    win_desc.width = 1600;
    win_desc.height = 900;
    win_desc.title = "Aurore Editor";
    return win_desc;
}

std::unique_ptr<rhi::Device> create_editor_device(platform::Application& app) {
    rhi::DeviceDesc device_desc{};
    device_desc.window = app.window().native_window();
    device_desc.width = app.window().pixel_size().width;
    device_desc.height = app.window().pixel_size().height;
    device_desc.enable_validation = true;
    return rhi::Device::create(device_desc);
}

// The one scene renderer draws the view, lit or unlit (ADR-0020): lit pipelines for the viewport
// images' formats, light culling and instance buffers. Its shaders are built next to it.
std::unique_ptr<scene_renderer::SceneRenderer> create_editor_renderer(rhi::Device& device) {
    scene_renderer::SceneRendererDesc renderer_desc{};
    renderer_desc.color_format = kViewportColorFormat;
    renderer_desc.entity_id_output = true;
    // The optional visible environment (ADR-0023 section 7): the lit view only; a preview
    // renderer never creates this pipeline.
    renderer_desc.environment_background = true;
    try {
        return std::make_unique<scene_renderer::SceneRenderer>(device, renderer_desc);
    } catch (const std::exception& ex) {
        AURORE_LOG_ERROR("Editor", "Cannot create the scene renderer: {}", ex.what());
        throw EditorStartupError("scene renderer");
    }
}

// The 1x1 white texture the entity's DemoColor tints (ADR-0020 section 4).
rhi::Texture load_white_texture(rhi::Device& device) {
    const rhi::Texture white_texture =
        device.create_texture_from_file(core::path_from_utf8(AURORE_EDITOR_WHITE_TEXTURE));
    if (!white_texture.valid()) {
        AURORE_LOG_ERROR("Editor", "Cannot load the default white texture {}",
                         AURORE_EDITOR_WHITE_TEXTURE);
        throw EditorStartupError("white texture");
    }
    return white_texture;
}

// Ends the open sculpt or paint stroke (one undo entry) and logs it.
void log_stroke_end(const TerrainStrokeEnd& end) {
    if (!end.ended) {
        return;
    }
    const bool paint = end.settings.brush == editor::SculptBrush::Paint;
    AURORE_LOG_INFO("Editor",
                    "Terrain stroke ({}{}) on entity {}:{}: {} x {} samples from ({}, {}), {}",
                    editor::kSculptBrushNames[static_cast<std::size_t>(end.settings.brush)],
                    paint ? " layer " + std::to_string(end.settings.layer) : std::string{},
                    end.entity.index, end.entity.generation, end.rect.width, end.rect.depth,
                    end.rect.x, end.rect.z, end.recorded ? "one undo entry" : "nothing recorded");
}

void log_plant_stroke_end(const PlantStrokeEnd& end) {
    if (end.ended) {
        AURORE_LOG_INFO("Editor", "Plant stroke: {} added, {} removed, {}", end.added, end.removed,
                        end.recorded ? "one undo entry" : "nothing recorded");
    }
}

nlohmann::json entity_json(ecs::Entity entity) {
    return nlohmann::json{{"index", entity.index}, {"generation", entity.generation}};
}

// A domain result (ok + message) as a command result.
CommandResult outcome(bool ok, std::string message) {
    return ok ? CommandResult::success(std::move(message))
              : CommandResult::failed(std::move(message));
}

// A failure that is also logged as an error.
CommandResult logged_failure(std::string message) {
    AURORE_LOG_ERROR("Editor", "{}", message);
    return CommandResult::failed(std::move(message));
}

// A creation command's result: the new entity, selected (one undoable entry).
CommandResult created_result(const ecs::Registry& registry, std::string_view what,
                             ecs::Entity created) {
    if (created == ecs::kNullEntity) {
        return CommandResult::failed("Create " + std::string(what) + " failed");
    }
    return CommandResult::success(
        std::format("Created {} {}:{}", what, created.index, created.generation),
        nlohmann::json{
            {"entity", entity_json(created)},
            {"guid", std::format("{:016x}", registry.get<ecs::EntityGuid>(created).value)}});
}

} // namespace

EditorApp::EditorApp(assets::Project project, EditorOptions options)
    : project_(std::move(project)), scenario_(std::move(options.scenario)),
      app_(editor_window_desc(scenario_.has_value())), device_(create_editor_device(app_)),
      // Open the project before creating the renderer. Scene handles die before residency.
      residency_(*device_, database_, core::jobs::engine_pool()),
      scene_assets_(database_, residency_), project_opened_(open_project()),
      renderer_(create_editor_renderer(*device_)),
      transients_(std::make_unique<render_graph::TransientPool>(
          *device_, options.frames.transient_memory.value_or(render_graph::TransientMode::Aliased),
          options.frames.async_compute.value_or(true))),
      white_texture_(load_white_texture(*device_)),
      default_material_(residency_.material_table(), default_material_params()),
      draw_material_{.material_index = default_material_.material_index(),
                     .bindless_texture_index = white_texture_.bindless_index},
      error_material_(residency_.material_table(), error_material_params()),
      error_draw_material_{.material_index = error_material_.material_index(),
                           .bindless_texture_index = white_texture_.bindless_index},
      grass_material_(residency_.material_table(), grass_material_params()),
      grass_draw_material_{.material_index = grass_material_.material_index(),
                           .bindless_texture_index = white_texture_.bindless_index},
      imgui_initialized_(initialize_imgui()),
      vertex_buffer_(create_cube_buffer(rhi::BufferUsage::VertexBuffer,
                                        builtin_cube_geometry().positions.data(),
                                        sizeof(builtin_cube_geometry().positions))),
      attribute_buffer_(create_cube_buffer(rhi::BufferUsage::VertexBuffer,
                                           builtin_cube_geometry().attributes.data(),
                                           sizeof(builtin_cube_geometry().attributes))),
      index_buffer_(create_cube_buffer(rhi::BufferUsage::IndexBuffer,
                                       builtin_cube_geometry().indices.data(),
                                       sizeof(builtin_cube_geometry().indices))),
      builtin_meshes_registered_(register_builtin_meshes()), sphere_mesh_(find_demo_sphere()),
      editor_scene_(std::make_unique<scene_io::Scene>()), material_applier_(scene_assets_),
      material_context_(scene_assets_), environment_state_(*device_, scene_assets_),
      scene_clock_(options.frames.fixed_step, std::move(options.now)), terrain_feed_(*device_),
      terrain_textures_([this](core::AssetId id, assets::TextureRole role) {
          const std::uint32_t index = scene_assets_.stream_texture(id, role);
          return index != rhi::kInvalidBindlessIndex ? index : scene_renderer::kNoTexture;
      }) {

    // Owned beside the scene and selection; cleared when a scene load commits. Replays of
    // material edits (undo/redo) go through the resident materials (ADR-0021 section 9);
    // `material_context_` is the state the Inspector's Material entry shares with this file.
    edit_history_.set_material_applier(&material_applier_);
    // The terrain tool mode (0037:T003a) and the plant brush (0038:T004): edited in the
    // Inspector; a stroke is finished before anything replaces its scene or history.
    material_context_.terrain_tool = &terrain_tool_;
    material_context_.plant_tool = &plant_tool_;
    material_context_.animation_preview = &animation_preview_;

    // A scene given on the command line replaces the demo scene; run() loads it once the editor
    // is complete, so a failure still tears everything down.
    startup_scene_ = std::move(options.scene);
    scene_assets_.set_blocking(scenario_.has_value());
    if (const auto cache = editor::user_cache_path()) {
        residency_.set_plant_cache(*cache / "plants");
    }
    if (!startup_scene_.has_value()) {
        build_demo_scene();
    }

    // A unique_ptr so shutdown() can destroy the view before the UI renderer: it removes its image
    // token from the renderer's registry.
    view_panel_ = std::make_unique<editor::ViewportPanel>(*device_, ui_renderer_->images(),
                                                          options.frames.render_size);

    // The first projection precedes target creation. Use the requested aspect
    // immediately for the gizmo, follow camera and frame-selection operation.
    const auto initial = options.frames.render_size.value_or(RenderSize{16, 9});
    camera_.aspect = static_cast<float>(initial.width) / static_cast<float>(initial.height);
    if (options.frames.fixed_step) {
        AURORE_LOG_INFO("Editor", "Fixed scene step: {} seconds", *options.frames.fixed_step);
    }
    if (options.frames.transient_memory) {
        AURORE_LOG_INFO("Editor", "Transient memory: {}",
                        render_graph::transient_mode_name(transients_->mode()));
    }
    if (options.frames.async_compute) {
        AURORE_LOG_INFO("Editor", "Async compute: {}",
                        transients_->async_compute()    ? "on"
                        : *options.frames.async_compute ? "not supported by this device"
                                                        : "off");
    }
    if (options.frames.render_size) {
        AURORE_LOG_INFO("Editor", "Explicit viewport target: {}x{}", initial.width, initial.height);
    }
    // The long view range (ADR-0036 section 5): the scene renderer draws it with reverse-Z.
    camera_.near_plane = editor::kEditorNearPlane;
    camera_.far_plane = editor::kEditorFarPlane;

    // The project's default scene file (<project>/Assets/Scenes/editor_scene.json, ADR-0019 section
    // 1) until a scene is opened or saved elsewhere.
    scene_path_ = editor::default_scene_path(project_);

    // The thumbnails and the preview pane of the Assets window (0023:T003): a second,
    // preview-only scene renderer plus pooled images, shading with the editor's default material.
    try {
        asset_preview_ = std::make_unique<editor::AssetPreview>(
            *device_, residency_, draw_material_, ui_renderer_->images());
    } catch (const std::exception& ex) {
        AURORE_LOG_ERROR("Editor", "Cannot create the asset previews: {}", ex.what());
        throw EditorStartupError("asset previews");
    }
    // Every menu item, shortcut and panel button runs through the registry (0041:T003).
    register_menu_commands(
        commands_, [this] { return current_menu_state(); }, make_menu_operations());
    register_entity_commands(
        commands_, [this]() -> scene_io::Scene& { return *editor_scene_; },
        [this]() -> EditHistory& { return active_history(); },
        [this] { return play_session_.playing(); },
        [this] { return terrain_tool_.stroke.has_value() || plant_tool_.stroke.has_value(); },
        [this](std::string_view component) {
            auto& registry = editor_scene_->registry();
            if (component == "MeshRenderer" || component == "Vegetation") {
                static_cast<void>(resolve_mesh_references(registry, scene_assets_));
            }
            if (component == "MaterialRef" || component == "Vegetation") {
                static_cast<void>(resolve_material_references(registry, scene_assets_));
            }
        });
    register_automation_commands(
        commands_, [this]() -> scene_io::Scene& { return *editor_scene_; },
        [this]() -> EditHistory& { return active_history(); }, selection_, orbit_state_,
        [this] { return frame_action(); },
        [this] {
            return current_menu_state().gizmo_active || terrain_tool_.stroke.has_value() ||
                   plant_tool_.stroke.has_value();
        },
        [this] { return play_session_.playing(); });
    register_time_commands(
        commands_, [this]() -> scene_io::Scene& { return *editor_scene_; },
        [this]() -> EditHistory& { return active_history(); });
    register_weather_commands(
        commands_, [this]() -> scene_io::Scene& { return *editor_scene_; },
        [this]() -> EditHistory& { return active_history(); },
        [this] { return play_session_.playing(); });
    register_particle_commands(
        commands_, [this]() -> scene_io::Scene& { return *editor_scene_; },
        [this]() -> EditHistory& { return active_history(); },
        [this] { return play_session_.playing(); });
    play_session_.set_clip_source([this](const ecs::Registry& registry, ecs::Entity entity) {
        return editor::character_clips(registry, scene_assets_, entity);
    });
    register_animation_commands(
        commands_, [this]() -> scene_io::Scene& { return *editor_scene_; }, scene_assets_,
        [this]() -> AnimationPreview& { return current_animation_preview(); },
        [this] { return play_session_.playing(); });
    apply_user_settings();
    register_session_commands(commands_, *device_, *transients_);
    register_quality_command(commands_, [this] {
        return QualityState{
            .level = quality_,
            .render_size = {.width = view_panel_->width(), .height = view_panel_->height()}};
    });
    register_capture_command(commands_, [this] { return view_panel_->capture_view(); });
    register_window_capture_command(commands_, [this]() -> std::optional<CapturedView> {
        auto image = ui_renderer_->capture(kit::linear(kit::style().window));
        if (!image) {
            return std::nullopt;
        }
        return CapturedView{{static_cast<int>(image->width), static_cast<int>(image->height)},
                            std::move(image->rgba)};
    });
    add_list_command(commands_);
    if (options.automation) {
        try {
            automation_ = std::make_unique<AutomationPipe>();
            AURORE_LOG_INFO("Editor", "Automation listening on {}", automation_->name());
        } catch (const std::exception& error) {
            AURORE_LOG_WARN("Editor", "Automation unavailable: {}", error.what());
        }
    }

    last_width_ = app_.window().pixel_size().width;
    last_height_ = app_.window().pixel_size().height;
    last_mouse_x_ = app_.input().state().mouse_x();
    last_mouse_y_ = app_.input().state().mouse_y();
}

EditorApp::~EditorApp() = default;

bool EditorApp::open_project() {
    try {
        database_.open_project(project_);
    } catch (const std::exception& ex) {
        AURORE_LOG_ERROR("Editor", "Cannot open the project: {}", ex.what());
        throw EditorStartupError("project");
    }
    return true;
}

bool EditorApp::initialize_imgui() {
    // A scenario has no settings file.
    kit::create_context(scenario_ ? nullptr : kLayoutFile, AURORE_EDITOR_FONTS_DIR);
    // A start without a saved layout gets the default arrangement; apply_user_settings() decides
    // about one of an older version. A scenario gets the arrangement when it captures the window.
    apply_initial_layout_ =
        scenario_ ? std::ranges::any_of(scenario_->frames, &ScenarioFrame::capture_window)
                  : editor::dock_settings_are_fresh(kLayoutFile);

    // While the mouse is captured in Play, the interface gets no mouse or keyboard message
    // (ADR-0027 section 6); the platform still records them for the actions, Escape and Ctrl+P. The
    // private bridge (ADR-0047 Decision 2) is the only path of native UI events to ImGui.
    imgui_platform_ = std::make_unique<editor::ImGuiPlatform>(app_.window(), imgui_input_blocked_);

    // The renderer over the RHI (ADR-0047 Decision 3): ImGui's textures, the views' and the
    // previews' image tokens, and the draws recorded into the swapchain's rendering.
    try {
        ui_renderer_ = std::make_unique<editor::ui::UiRenderer>(*device_);
    } catch (const std::exception& ex) {
        AURORE_LOG_ERROR("Editor", "Cannot create the UI renderer: {}", ex.what());
        throw EditorStartupError("UI renderer");
    }
    return true;
}

rhi::BufferHandle EditorApp::create_cube_buffer(rhi::BufferUsage usage, const void* data,
                                                std::size_t size) {
    rhi::BufferDesc buffer_desc{};
    buffer_desc.size = size;
    buffer_desc.usage = usage | rhi::BufferUsage::TransferDst;
    buffer_desc.memory = rhi::MemoryUsage::GpuOnly;
    const rhi::BufferHandle buffer = device_->create_buffer(buffer_desc);
    device_->upload_buffer_data(buffer, 0, data, size);
    return buffer;
}

void EditorApp::register_marker_mesh(core::AssetId id, const MarkerGeometry& geometry) {
    const rhi::BufferHandle positions =
        create_cube_buffer(rhi::BufferUsage::VertexBuffer, geometry.positions.data(),
                           geometry.positions.size() * sizeof(geometry.positions[0]));
    const rhi::BufferHandle attributes =
        create_cube_buffer(rhi::BufferUsage::VertexBuffer, geometry.attributes.data(),
                           geometry.attributes.size() * sizeof(geometry.attributes[0]));
    const rhi::BufferHandle indices =
        create_cube_buffer(rhi::BufferUsage::IndexBuffer, geometry.indices.data(),
                           geometry.indices.size() * sizeof(geometry.indices[0]));
    marker_buffers_.insert(marker_buffers_.end(), {positions, attributes, indices});
    scene_assets_.register_builtin_mesh(
        id, assets::MeshAsset{.vertex_buffer = positions,
                              .index_buffer = indices,
                              .index_count = static_cast<std::uint32_t>(geometry.indices.size()),
                              .bounds = geometry.bounds,
                              .attribute_buffer = attributes});
}

bool EditorApp::register_builtin_meshes() {
    // The built-in cube: 24 vertices with per-face normals in the same position + attribute
    // stream form as an imported mesh (builtin_cube.hpp), uploaded once by the constructor.
    // The cube's already-uploaded buffers are adopted as a BUILT-IN mesh asset under a
    // fixed, well-known id (SceneAssets::register_builtin_mesh, ADR-0019 section 2; this cube
    // has no source glTF file to import from) so every entity can reference it the same way a
    // real imported mesh is referenced (an core::AssetId, world::MeshRenderer::mesh) and a saved
    // scene's cube references resolve again after a relaunch.
    // Local bounds are the cube's vertex extents (+-0.5) so Frame Selected can fit a built-in
    // entity the same way it fits an imported one.
    const core::AssetId cube_mesh = editor::builtin_cube_id();
    constexpr float kCubeHalf = editor::kBuiltinCubeHalfExtent;
    scene_assets_.register_builtin_mesh(
        cube_mesh, assets::MeshAsset{
                       .vertex_buffer = vertex_buffer_,
                       .index_buffer = index_buffer_,
                       .index_count = static_cast<std::uint32_t>(editor::kBuiltinCubeIndexCount),
                       .bounds = {.min = {-kCubeHalf, -kCubeHalf, -kCubeHalf},
                                  .max = {kCubeHalf, kCubeHalf, kCubeHalf},
                                  .valid = true},
                       .attribute_buffer = attribute_buffer_,
                   });

    // The light markers' meshes (ADR-0020 section 7): built-in like the cube, drawn by the editor
    // only (never saved in a scene). Their buffers are destroyed with the cube's at exit.
    register_marker_mesh(editor::builtin_point_marker_id(), editor::point_marker_geometry());
    register_marker_mesh(editor::builtin_directional_marker_id(),
                         editor::directional_marker_geometry());
    register_marker_mesh(editor::builtin_spot_marker_id(), editor::spot_marker_geometry());
    // The preview sphere and quad (ADR-0022 section 2): session-only like the markers, with
    // UVs and tangents so a material preview shows its maps.
    register_marker_mesh(editor::builtin_preview_sphere_id(), editor::preview_sphere_geometry());
    register_marker_mesh(editor::builtin_preview_quad_id(), editor::preview_quad_geometry());
    return true;
}

std::optional<core::AssetId> EditorApp::find_demo_sphere() {
    // The demo scene's imported mesh: `sphere.glb` is committed in the default Sandbox project
    // (0020:T001 moved it from assets/ with the same AssetId) and found through the project's
    // catalog, not loaded by a hardcoded path. A project without it simply gets no sphere. It is
    // a CC0 sphere, deliberately visually distinct from every other entity in the demo scene (all
    // cubes), so a screenshot alone makes "this is a real imported mesh" legible.
    std::optional<core::AssetId> sphere = database_.resolve_path("sphere.glb");
    if (!sphere.has_value()) {
        AURORE_LOG_INFO("Editor", "The project has no sphere.glb; the demo scene has no sphere");
    }
    return sphere;
}

void EditorApp::build_demo_scene() {
    const core::AssetId cube_mesh = editor::builtin_cube_id();
    // Hardcoded scene (T003 - the editor doesn't yet load a real scene
    // file; T005 adds load/save UI): a small parent/child hierarchy,
    // mirroring the retired scene_demo sample's fixture so the viewport has
    // something non-trivial to render/hierarchy panel (T004) has
    // something non-trivial to display.
    ecs::Entity root = editor_scene_->registry().create();
    editor_scene_->registry().emplace<world::Transform>(
        root, world::Transform{.scale = {1.2F, 1.2F, 1.2F}});

    ecs::Entity child_x = editor_scene_->registry().create();
    editor_scene_->registry().emplace<world::Transform>(
        child_x, world::Transform{.position = {2.0F, 0.0F, 0.0F}, .scale = {0.5F, 0.5F, 0.5F}});
    editor_scene_->set_parent(child_x, root);

    ecs::Entity child_y = editor_scene_->registry().create();
    editor_scene_->registry().emplace<world::Transform>(
        child_y, world::Transform{.position = {0.0F, 2.0F, 0.0F}, .scale = {0.5F, 0.5F, 0.5F}});
    editor_scene_->set_parent(child_y, root);

    // The real imported mesh - a root entity of its own, off to one side so it doesn't overlap
    // the cube hierarchy. The source glTF's own geometry is authored in tiny CAD units (this
    // specific asset's sphere radius is ~0.001 units, confirmed by inspecting its accessor
    // min/max directly - not assumed) rather than this project's usual ~1-unit scale, hence the
    // unusually large Transform::scale below to make it visible at the same camera distance as
    // the cube hierarchy.
    if (sphere_mesh_.has_value()) {
        const ecs::Entity sphere = editor_scene_->registry().create();
        editor_scene_->registry().emplace<world::Transform>(
            sphere,
            world::Transform{.position = {-3.0F, 0.0F, 0.0F}, .scale = {800.0F, 800.0F, 800.0F}});
        editor_scene_->registry().emplace<world::MeshRenderer>(
            sphere, world::MeshRenderer{.mesh = *sphere_mesh_, .first_index = 0});
        editor_scene_->registry().emplace<editor::DemoColor>(
            sphere, editor::DemoColor{.r = 0.9F, .g = 0.7F, .b = 0.2F});
    }

    editor::attach_default_renderables(editor_scene_->registry(), cube_mesh);
    editor_scene_->registry().get<editor::DemoColor>(root) = {.r = 0.9F, .g = 0.3F, .b = 0.3F};
    editor_scene_->registry().get<editor::DemoColor>(child_x) = {.r = 0.3F, .g = 0.9F, .b = 0.3F};
    editor_scene_->registry().get<editor::DemoColor>(child_y) = {.r = 0.3F, .g = 0.3F, .b = 0.9F};
    // The demo scene goes through the same resolution as a loaded one (loads the sphere).
    static_cast<void>(editor::resolve_mesh_references(editor_scene_->registry(), scene_assets_));

    // The demo scene's sun: a real `Sun` entity (ADR-0020 section 5), created after the cube
    // renderables so it carries a Light and no mesh. Loaded scenes are never given one.
    static_cast<void>(editor::create_demo_sun(*editor_scene_));
}

// Every authoring path records into the active history: the Play history while playing (edits
// on the runtime copy, discarded at Stop), the authored one otherwise (ADR-0026 section 3).
EditHistory& EditorApp::active_history() {
    return play_session_.active_history(edit_history_);
}

void EditorApp::block_imgui_input(bool blocked) {
    imgui_input_blocked_ = blocked;
    // The capturing click's button-up never arrives while blocked: no button stays held.
    kit::block_input(blocked);
}

void EditorApp::release_capture(CaptureRelease reason) {
    app_.window().release_cursor();
    block_imgui_input(false);
    AURORE_LOG_INFO("Editor", "Mouse released: {}", editor::capture_release_text(reason));
}

void EditorApp::invalidate_all_picking() {
    view_panel_->invalidate_picking();
}

// Save, Load, Import and terrain or vegetation creation are refused while playing (ADR-0026
// section 3): nothing changes and the reason is the command's Refused result (the log has it
// once, refuse_while_playing).
std::optional<std::string> EditorApp::play_refusal_for(MenuCommand command) {
    std::optional<PlayGuardedAction> action;
    switch (command) {
    case MenuCommand::ImportMesh:
        action = PlayGuardedAction::ImportMesh;
        break;
    case MenuCommand::ImportEnvironment:
        action = PlayGuardedAction::ImportEnvironment;
        break;
    case MenuCommand::NewScene:
    case MenuCommand::LoadScene:
        action = PlayGuardedAction::LoadScene;
        break;
    case MenuCommand::SaveScene:
    case MenuCommand::SaveSceneAs:
        action = PlayGuardedAction::SaveScene;
        break;
    case MenuCommand::CreateTerrain:
        action = PlayGuardedAction::EditTerrainData;
        break;
    case MenuCommand::CreateVegetation:
        action = PlayGuardedAction::EditVegetationData;
        break;
    default:
        break;
    }
    if (!action.has_value()) {
        return std::nullopt;
    }
    return editor::refuse_while_playing(play_session_, *action);
}

// The one status channel (0041:T003): the status line shows the last result that has a
// message; a closed dialog shows nothing.
void EditorApp::report(const CommandResult& result) {
    if (result.status == CommandStatus::Cancelled || result.message.empty()) {
        return;
    }
    status_ = result.message;
    status_failed_ = !result.ok();
}

// Every menu item, shortcut and panel button runs here; a refusal or a bad call is logged, and
// the result reaches the status line.
CommandResult EditorApp::run_command(std::string_view name, const nlohmann::json& arguments) {
    CommandResult result = commands_.run(name, arguments);
    switch (result.status) {
    case CommandStatus::Refused:
        AURORE_LOG_INFO("Editor", "{} refused: {}", name, result.message);
        break;
    case CommandStatus::InvalidArguments:
    case CommandStatus::UnknownCommand:
        AURORE_LOG_WARN("Editor", "{}", result.message);
        break;
    case CommandStatus::Ok:
    case CommandStatus::Cancelled:
    case CommandStatus::Failed:
        break;
    }
    report(result);
    return result;
}

// Operations shared by the keyboard shortcuts, the Hierarchy buttons and the
// main menu bar (ADR-0019 section 4): each menu item calls exactly what the existing
// control already runs, so they cannot diverge.
CommandResult EditorApp::save_scene_to(const std::filesystem::path& path) {
    if (std::optional<std::string> refusal =
            editor::refuse_while_playing(play_session_, PlayGuardedAction::SaveScene)) {
        return CommandResult::refused(std::move(*refusal));
    }
    // Edited materials are written with the scene (ADR-0021 section 9); a failure keeps
    // that material dirty and is reported, and the scene is still written.
    const editor::MaterialSaveSummary saved_materials = editor::save_dirty_materials(scene_assets_);
    if (!saved_materials.failures.empty()) {
        material_context_.report(false, "Material save failed: " + saved_materials.failures[0]);
    } else if (saved_materials.saved != 0) {
        material_context_.report(true,
                                 "Saved " + std::to_string(saved_materials.saved) + " material(s)");
    }
    const std::string text = core::to_utf8(path);
    finish_stroke();
    edit_history_.finish_interactions(editor_scene_->registry());
    try {
        editor::ensure_default_scene_folder(project_, path);
        if (auto saved = editor_scene_->save(path); !saved) {
            return logged_failure("Scene save failed: " + saved.error().message);
        }
        edit_history_.mark_saved();
        scene_path_ = path;
        scene_has_file_ = true;
        AURORE_LOG_INFO("Editor", "Scene saved to {}", text);
        return CommandResult::success("Scene saved to " + text, nlohmann::json{{"path", text}});
    } catch (const std::exception& ex) {
        return logged_failure(std::string("Scene save failed: ") + ex.what());
    }
}

void EditorApp::rebuild_play_terrain() {
    if (!play_session_.playing()) {
        return;
    }
    const editor::PlayFrameResult rebuilt =
        play_session_.rebuild_terrain(editor_scene_, selection_);
    if (!rebuilt.error.empty()) {
        invalidate_all_picking();
        report(CommandResult::failed(rebuilt.error));
    } else {
        AURORE_LOG_INFO("Editor", "Play terrain collision rebuilt from its samples");
    }
}

// A sculpt stroke moves the surface: the plants follow on the stroke's own entry (0038:T004).
void EditorApp::resnap_after(std::uint64_t pushes_before) {
    const std::size_t moved =
        editor::resnap_plants(editor_scene_->registry(), active_history(), pushes_before);
    if (moved > 0) {
        AURORE_LOG_INFO("Editor", "Re-snapped {} plants to the terrain", moved);
    }
}

void EditorApp::finish_stroke() {
    const std::uint64_t pushes = active_history().pushes();
    const editor::TerrainStrokeEnd end = editor::finish_terrain_stroke(terrain_tool_);
    log_stroke_end(end);
    if (end.heights_changed()) {
        resnap_after(pushes);
        rebuild_play_terrain();
    }
    log_plant_stroke_end(editor::finish_plant_stroke(plant_tool_));
}

CommandResult EditorApp::load_scene_from(const std::filesystem::path& path) {
    if (std::optional<std::string> refusal =
            editor::refuse_while_playing(play_session_, PlayGuardedAction::LoadScene)) {
        return CommandResult::refused(std::move(*refusal));
    }
    finish_stroke();
    const std::string text = core::to_utf8(path);
    // Scene::load() emplaces newly-created entities into the existing Registry rather
    // than replacing it (M11) - a fresh Scene is constructed and loaded into instead
    // (as the retired scene_demo sample's Key::K handling did). MeshRenderer and MaterialRef
    // round-trip through Scene serialization; DemoColor remains session-local - re-attach
    // so the reloaded hierarchy remains visible. A load error (ADR-0042 Decision 4) or a
    // preparation exception is reported and leaves the editor running on the current scene
    // (spec 0012 R4).
    scene_assets_.begin_scene();
    try {
        auto loaded = editor::load_scene_preserving_selection(
            editor_scene_, selection_, edit_history_, path, [&](scene_io::Scene& reloaded) {
                // A scene load never fails for unresolved meshes: they are logged once per
                // id, keep their entities and references, and are counted in the status line.
                static_cast<void>(editor::prepare_editor_scene(reloaded.registry(), scene_assets_));
            });
        if (!loaded) {
            return logged_failure("Scene load failed: " + loaded.error().message);
        }
        scene_assets_.end_scene();
        scene_loading_ = true;
        environment_state_.scene_replaced();
        reset_fog_history_ = true;
        restart_particles_ = true;
        scene_path_ = path;
        scene_has_file_ = true;
        AURORE_LOG_INFO("Editor", "Scene reloaded from {}", text);
        return CommandResult::success("Scene loaded from " + text, nlohmann::json{{"path", text}});
    } catch (const std::exception& ex) {
        return logged_failure(std::string("Scene load failed: ") + ex.what());
    }
}

// File > New Scene (0041:T004): an empty scene, committed like a load (selection epoch, history
// cleared).
CommandResult EditorApp::new_scene_action() {
    if (std::optional<std::string> refusal =
            editor::refuse_while_playing(play_session_, PlayGuardedAction::LoadScene)) {
        return CommandResult::refused(std::move(*refusal));
    }
    finish_stroke();
    editor::replace_with_empty_scene(editor_scene_, selection_, edit_history_);
    scene_assets_.begin_scene();
    scene_assets_.end_scene();
    environment_state_.scene_replaced();
    reset_fog_history_ = true;
    restart_particles_ = true;
    scene_path_ = editor::default_scene_folder(project_) / "untitled.json";
    scene_has_file_ = false;
    const std::string text = core::to_utf8(scene_path_);
    AURORE_LOG_INFO("Editor", "New empty scene; Save writes {}", text);
    return CommandResult::success("New empty scene", nlohmann::json{{"path", text}});
}

// While playing, an undone or redone stroke reaches the collision too (it may be any entry, so
// the rebuild is unconditional; nothing is built without a terrain).
CommandResult EditorApp::undo_action() {
    finish_stroke();
    if (!active_history().undo(*editor_scene_, selection_)) {
        return CommandResult::refused("nothing to undo");
    }
    rebuild_play_terrain();
    return CommandResult::success("Undid the last edit");
}

CommandResult EditorApp::redo_action() {
    finish_stroke();
    if (!active_history().redo(*editor_scene_, selection_)) {
        return CommandResult::refused("nothing to redo");
    }
    rebuild_play_terrain();
    return CommandResult::success("Redid the last undone edit");
}

CommandResult EditorApp::duplicate_action() {
    ecs::Registry& registry = editor_scene_->registry();
    const ecs::Entity copy =
        active_history().duplicate(*editor_scene_, selection_, selection_.all(registry));
    if (copy == ecs::kNullEntity) {
        return CommandResult::refused("nothing to duplicate (no valid selection)");
    }
    const std::size_t count = selection_.all(registry).size();
    std::string message = count > 1 ? std::format("Duplicated {} entities", count)
                                    : "Duplicated as " + entity_label(registry, copy);
    AURORE_LOG_INFO("Editor", "{} (main copy {}:{})", message, copy.index, copy.generation);
    return CommandResult::success(std::move(message),
                                  nlohmann::json{{"entity", entity_json(copy)}});
}

CommandResult EditorApp::delete_action() {
    ecs::Registry& registry = editor_scene_->registry();
    const std::span<const ecs::Entity> entities = selection_.all(registry);
    if (entities.empty()) {
        return CommandResult::refused("nothing to delete (no valid selection)");
    }
    if (play_session_.playing() && std::ranges::any_of(entities, [&](ecs::Entity entity) {
            return registry.has<world::Terrain>(entity) || registry.has<world::Vegetation>(entity);
        })) {
        return CommandResult::refused("Stop Play before deleting terrain or vegetation");
    }
    const std::string label = entities.size() > 1 ? std::format("{} entities", entities.size())
                                                  : entity_label(registry, entities.back());
    if (!active_history().erase(*editor_scene_, selection_, entities)) {
        return CommandResult::failed("Could not delete " + label);
    }
    return CommandResult::success("Deleted " + label);
}

CommandResult EditorApp::rename_action() {
    edit_entity_name();
    return CommandResult::success("Type the name in the Inspector");
}

// The main entity stays the main one, so that the Inspector does not jump.
CommandResult EditorApp::select_all_action() {
    ecs::Registry& registry = editor_scene_->registry();
    std::vector<ecs::Entity> entities = editor::hierarchy_order(registry);
    if (entities.empty()) {
        return CommandResult::refused("the scene has no entity");
    }
    if (const ecs::Entity main = selection_.selected(registry); main != ecs::kNullEntity) {
        entities.push_back(main);
    }
    selection_.select_all(registry, std::move(entities));
    return CommandResult::success(
        std::format("Selected {} entities", selection_.all(registry).size()));
}

// Create menu / Hierarchy buttons: one undoable entry, a child of the selection or a root,
// selected on creation.
CommandResult EditorApp::create_empty_action() {
    return created_result(editor_scene_->registry(), "entity",
                          active_history().create(*editor_scene_, selection_,
                                                  selection_.selected(editor_scene_->registry())));
}

CommandResult EditorApp::create_light_action(world::LightType type) {
    // In the order of world::LightType.
    constexpr std::array<std::string_view, 3> kNames{"directional light", "point light",
                                                     "spot light"};
    return created_result(
        editor_scene_->registry(), kNames.at(static_cast<std::size_t>(type)),
        active_history().create_light(*editor_scene_, selection_,
                                      selection_.selected(editor_scene_->registry()), type));
}

// Create > Terrain (0037:T003): a root entity with a generated terrain, one undoable entry;
// refused in Play (ADR-0035 section 5) and while the scene has a terrain (one per scene).
CommandResult EditorApp::create_terrain_action() {
    if (std::optional<std::string> refusal =
            editor::refuse_while_playing(play_session_, PlayGuardedAction::EditTerrainData)) {
        return CommandResult::refused(std::move(*refusal));
    }
    const std::uint64_t pushes = active_history().pushes();
    const ecs::Entity created =
        editor::create_terrain_entity(*editor_scene_, active_history(), selection_);
    if (created == ecs::kNullEntity) {
        constexpr std::string_view kOneTerrain =
            "Create Terrain refused: the scene already has a terrain (one terrain per scene)";
        AURORE_LOG_WARN("Editor", "{}", kOneTerrain);
        return CommandResult::refused(std::string(kOneTerrain));
    }
    const std::uint32_t samples =
        editor_scene_->registry().get<world::Terrain>(created).sample_count;
    AURORE_LOG_INFO("Editor", "Created terrain entity {}:{} ({} x {} samples)", created.index,
                    created.generation, samples, samples);
    resnap_after(pushes);
    return created_result(editor_scene_->registry(), "terrain", created);
}

// Create > Vegetation (0038:T004): a root entity with an empty vegetation, one undoable entry;
// refused in Play and while the scene has a vegetation (one per scene, ADR-0037 section 7).
CommandResult EditorApp::create_vegetation_action() {
    if (std::optional<std::string> refusal =
            editor::refuse_while_playing(play_session_, PlayGuardedAction::EditVegetationData)) {
        return CommandResult::refused(std::move(*refusal));
    }
    const ecs::Entity created =
        editor::create_vegetation_entity(*editor_scene_, active_history(), selection_);
    if (created == ecs::kNullEntity) {
        constexpr std::string_view kOneVegetation = "Create Vegetation refused: the scene already "
                                                    "has a vegetation (one vegetation per scene)";
        AURORE_LOG_WARN("Editor", "{}", kOneVegetation);
        return CommandResult::refused(std::string(kOneVegetation));
    }
    AURORE_LOG_INFO("Editor", "Created vegetation entity {}:{}", created.index, created.generation);
    return created_result(editor_scene_->registry(), "vegetation", created);
}

// The orbit state changes here; the matrices of an already-built frame are unchanged, so
// the result shows on the next frame.
CommandResult EditorApp::frame_action() {
    const ecs::Entity framed = selection_.selected(editor_scene_->registry());
    const editor::FrameCamera frame_camera{.vertical_fov_radians = camera_.fov_radians,
                                           .aspect = camera_.aspect,
                                           .min_distance = kMinOrbitDistance,
                                           .max_distance = kMaxOrbitDistance};
    const std::span<const ecs::Entity> entities = selection_.all(editor_scene_->registry());
    const auto fit = editor::frame_entities(editor_scene_->registry(), scene_assets_, entities,
                                            frame_camera, current_poses());
    if (fit.has_value()) {
        orbit_state_.target = fit->target;
        orbit_state_.distance = fit->distance;
        AURORE_LOG_INFO("Editor",
                        "Frame {} selected, main entity {}:{}: target ({:.3f}, {:.3f}, {:.3f}), "
                        "distance {:.3f}",
                        entities.size(), framed.index, framed.generation, fit->target.x,
                        fit->target.y, fit->target.z, fit->distance);
        return CommandResult::success(
            entities.size() > 1
                ? std::format("Framed {} entities", entities.size())
                : std::format("Framed entity {}:{}", framed.index, framed.generation),
            nlohmann::json{{"entity", entity_json(framed)},
                           {"target", {fit->target.x, fit->target.y, fit->target.z}},
                           {"distance", fit->distance}});
    }
    return CommandResult::refused("nothing to frame (no valid selection)");
}

std::filesystem::path EditorApp::scene_dialog_folder() const {
    try {
        editor::ensure_default_scene_folder(project_, scene_path_);
    } catch (const std::exception& ex) {
        AURORE_LOG_WARN("Editor", "Cannot create the default scene folder: {}", ex.what());
    }
    return scene_path_.parent_path();
}

CommandResult EditorApp::import_environment_from(const std::filesystem::path& path) {
    if (std::optional<std::string> refusal =
            editor::refuse_while_playing(play_session_, PlayGuardedAction::ImportEnvironment)) {
        return CommandResult::refused(std::move(*refusal));
    }
    const editor::EnvironmentImportResult imported = editor::import_environment(database_, path);
    if (!imported.ok) {
        return CommandResult::failed(imported.message);
    }
    return CommandResult::success(imported.message,
                                  nlohmann::json{{"asset", imported.id.to_string()}});
}

CommandResult EditorApp::import_mesh_from(const std::filesystem::path& path) {
    if (std::optional<std::string> refusal =
            editor::refuse_while_playing(play_session_, PlayGuardedAction::ImportMesh)) {
        return CommandResult::refused(std::move(*refusal));
    }
    const editor::ImportResult imported =
        editor::import_model(scene_assets_, *editor_scene_, selection_, active_history(), path);
    if (!imported.ok) {
        return CommandResult::failed(imported.message);
    }
    return CommandResult::success(
        imported.message,
        nlohmann::json{{"asset", imported.id.to_string()}, {"root", entity_json(imported.root)}});
}

// A mesh released over a view image is placed where the drop rule says; a material is assigned
// to the entity under the drop texel (ADR-0022 sections 5 and 6). Every failure changes
// nothing and says why once (the log and the status line; a material also the
// Inspector's Material line).
void EditorApp::handle_asset_drop(const AssetDropRequest& drop) {
    if (drop.kind == assets::AssetKind::Mesh) {
        const std::optional<editor::DropPoint> point = view_panel_->drop_point_at(drop.cursor);
        editor::ImportResult placed;
        if (point.has_value()) {
            placed = editor::place_cataloged_mesh(scene_assets_, *editor_scene_, selection_,
                                                  active_history(), drop.id, point->position);
        } else {
            placed.message = "Not placed: the view under the cursor is not available";
            AURORE_LOG_ERROR("Editor", "{}", placed.message);
        }
        report(outcome(placed.ok, placed.message));
    } else if (drop.kind == assets::AssetKind::Material) {
        // The pick's own texel mapping and readback rules (a stale frame or scene epoch is
        // unavailable).
        const std::optional<editor::ViewportTexel> texel =
            editor::viewport_texel_at(view_panel_->image_region(), drop.cursor);
        editor::AuthoringResult assigned;
        if (texel.has_value()) {
            assigned = editor::drop_material(
                scene_assets_, editor_scene_->registry(), active_history(), selection_, *texel,
                drop.id, [&](std::uint32_t x, std::uint32_t y, std::uint64_t scene_epoch) {
                    return view_panel_->read_pixel(x, y, scene_epoch);
                });
        } else {
            assigned = editor::assign_dropped_material(scene_assets_, editor_scene_->registry(),
                                                       active_history(), std::nullopt, drop.id);
        }
        material_context_.report(assigned.ok, assigned.message);
        // The Inspector shows its line only for an entity with a mesh; the status
        // line is always visible.
        report(outcome(assigned.ok, assigned.message));
    } else if (drop.kind == assets::AssetKind::Environment) {
        // The scene environment (ADR-0023 sections 2 and 6): one undo step; the asset must be
        // an environment of the project. The GPU build follows on the next frame.
        const editor::AuthoringResult set = editor::drop_environment(
            database_.catalog(), *editor_scene_, active_history(), drop.id);
        report(outcome(set.ok, set.message));
        if (set.ok) {
            AURORE_LOG_INFO("Editor", "{}", set.message);
        } else {
            AURORE_LOG_WARN("Editor", "{}", set.message);
        }
    }
}

AnimationPreview& EditorApp::current_animation_preview() {
    animation_preview_.follow(selection_.all(editor_scene_->registry()), selection_.scene_epoch(),
                              scene_clock_.seconds());
    return animation_preview_;
}

std::vector<editor::PosedModel> EditorApp::current_poses() {
    const ecs::Registry& registry = editor_scene_->registry();
    return play_session_.playing()
               ? editor::play_poses(registry, scene_assets_, play_session_.animations(),
                                    play_session_.display_alpha())
               : current_animation_preview().poses(registry, scene_assets_);
}

// Play mode controls (ADR-0026 sections 4, 5 and 7): the Play menu, the bar's controls, Ctrl+P
// and Escape. Each scene swap invalidates picking (the selection epoch changes too); a
// refusal or failure is the command's result (and the log, PlaySession).
CommandResult EditorApp::play_action() {
    finish_stroke();
    if (play_session_.paused()) {
        play_session_.resume();
        return CommandResult::success("Play resumed");
    }
    // The editor view's horizontal facing now: the follow camera's starting yaw (ADR-0029
    // section 2), or without one the yaw `move` is relative to for the session (ADR-0028
    // section 6). The editor view itself is not moved by Play.
    const editor::PlayStartResult started = play_session_.play(
        editor_scene_, selection_,
        [&](scene_io::Scene& runtime) {
            static_cast<void>(editor::prepare_editor_scene(runtime.registry(), scene_assets_));
        },
        editor::reference_yaw_from_view(camera_.target - camera_.position));
    if (started.status == editor::PlayStartStatus::Started) {
        reset_fog_history_ = true;
        restart_particles_ = true;
        animation_preview_.clear();
        scene_clock_.begin_play();
        invalidate_all_picking();
        input_panel_model_.clear();
        return CommandResult::success("Playing: " + std::to_string(started.bodies) +
                                          " physics bodies",
                                      nlohmann::json{{"bodies", started.bodies}});
    }
    if (started.status == editor::PlayStartStatus::Failed) {
        return CommandResult::failed(started.message);
    }
    return CommandResult::refused(started.message);
}

CommandResult EditorApp::stop_action() {
    finish_stroke();
    if (!play_session_.stop(editor_scene_, selection_)) {
        return CommandResult::refused("not playing");
    }
    reset_fog_history_ = true;
    restart_particles_ = true;
    invalidate_all_picking();
    return CommandResult::success("Stopped: the scene is back as it was before Play");
}

CommandResult EditorApp::step_action() {
    const editor::PlayFrameResult stepped = play_session_.step_once(editor_scene_, selection_);
    if (!stepped.error.empty()) {
        invalidate_all_picking();
        return CommandResult::failed(stepped.error);
    }
    return CommandResult::success("Stepped one tick");
}

MenuState EditorApp::current_menu_state() {
    return editor::MenuState{.can_undo = active_history().can_undo(),
                             .can_redo = active_history().can_redo(),
                             .has_selection =
                                 selection_.selected(editor_scene_->registry()) != ecs::kNullEntity,
                             .assets_panel_open = assets_panel_open_,
                             .log_panel_open = log_panel_open_,
                             .lit = view_panel_->mode() == ViewMode::Lit,
                             .show_all_colliders = show_all_colliders_,
                             .half_resolution = user_settings_.half_resolution,
                             .quality = quality_,
                             .tool = tools_.tool,
                             .local_axes = tools_.local_axes,
                             .snap = tools_.snap,
                             .gizmo_active = kit::gizmo_active(),
                             .playing = play_session_.playing(),
                             .paused = play_session_.paused()};
}

void EditorApp::apply_user_settings() {
    if (scenario_) {
        return;
    }
    user_settings_path_ = editor::user_settings_path();
    if (user_settings_path_.has_value()) {
        user_settings_ = editor::load_user_settings(*user_settings_path_);
        tools_.steps = user_settings_.snap;
    }
    replace_older_layout();
    apply_half_resolution();
    const std::optional<scene_renderer::QualityLevel> chosen = user_settings_.quality;
    const scene_renderer::QualityLevel level = chosen.value_or(
        scene_renderer::default_quality_level(device_->capabilities(), device_->memory_budget()));
    const char* name = scene_renderer::quality_level_name(level);
    if (const auto error = renderer_->set_quality(scene_renderer::quality_profile(level))) {
        AURORE_LOG_WARN("Editor", "Quality {} not applied, {} stays: {}", name,
                        scene_renderer::quality_level_name(quality_), *error);
        return;
    }
    quality_ = level;
    apply_asset_budget();
    AURORE_LOG_INFO("Editor", "Quality: {} ({})", name,
                    chosen.has_value() ? "chosen on this machine" : "default for this device");
}

// A saved layout arranges the windows of its version: one of an older version is moved aside once,
// before the first frame reads it, and the default arrangement applies.
void EditorApp::replace_older_layout() {
    if (!user_settings_path_.has_value() || user_settings_.layout_version >= kDockLayoutVersion) {
        return;
    }
    const auto backup = editor::retire_dock_settings(kLayoutFile);
    if (!backup) {
        AURORE_LOG_WARN("Editor", "The saved window layout stays, it could not be moved: {}",
                        backup.error());
        return;
    }
    if (!backup->empty()) {
        AURORE_LOG_INFO("Editor", "New window layout; the previous one is kept as {}",
                        core::to_utf8(*backup));
    }
    apply_initial_layout_ = true;
    user_settings_.layout_version = kDockLayoutVersion;
    keep_user_settings();
}

void EditorApp::apply_half_resolution() {
    view_panel_->set_half_resolution(user_settings_.half_resolution);
    if (user_settings_.half_resolution) {
        AURORE_LOG_INFO("Editor", "The view renders at half resolution");
    }
}

void EditorApp::keep_user_settings() {
    if (!user_settings_path_.has_value()) {
        return;
    }
    if (const auto error = editor::save_user_settings(*user_settings_path_, user_settings_)) {
        AURORE_LOG_WARN("Editor", "The settings are not kept for the next start: {}", *error);
    }
}

void EditorApp::apply_asset_budget() {
    const scene_renderer::ResidencyQuality quality =
        scene_renderer::quality_profile(quality_).residency;
    residency_.set_budget({.memory_bytes = quality.memory_bytes,
                           .texture_slots = quality.texture_slots,
                           .upload_bytes_per_frame = quality.upload_bytes_per_frame});
}

// One line once a loaded scene is complete, with the figures the budget is judged by.
void EditorApp::log_loaded_scene() {
    const residency::Stats stats = residency_.stats();
    if (scene_loading_ && stats.loading == 0) {
        scene_loading_ = false;
        const residency::Budget& budget = residency_.budget();
        AURORE_LOG_INFO("Editor",
                        "Assets loaded: {} of {} MiB, {} of {} texture slots, {} materials, {} "
                        "evicted, at most {:.1f} of {:.1f} MiB uploaded in a frame",
                        stats.resident_bytes >> 20U, budget.memory_bytes >> 20U, stats.textures,
                        budget.texture_slots, stats.materials, stats.evictions,
                        static_cast<double>(stats.peak_uploaded_bytes) / (1U << 20U),
                        static_cast<double>(budget.upload_bytes_per_frame) / (1U << 20U));
    }
}

CommandResult EditorApp::set_quality_action(scene_renderer::QualityLevel level) {
    const char* name = scene_renderer::quality_level_name(level);
    if (const auto error = renderer_->set_quality(scene_renderer::quality_profile(level))) {
        return logged_failure(std::format("Quality {} not applied, {} stays: {}", name,
                                          scene_renderer::quality_level_name(quality_), *error));
    }
    quality_ = level;
    apply_asset_budget();
    AURORE_LOG_INFO("Editor", "Quality: {}", name);
    user_settings_.quality = level;
    keep_user_settings();
    return CommandResult::success(std::format("Quality: {}", name),
                                  nlohmann::json{{"level", name}});
}

MenuOperations EditorApp::make_menu_operations() {
    return editor::MenuOperations{
        .refusal = [this](MenuCommand command) { return play_refusal_for(command); },
        .unsaved =
            [this] {
                if (scenario_) {
                    return false;
                }
                finish_stroke();
                active_history().finish_interactions(editor_scene_->registry());
                return unsaved_work();
            },
        .ask_unsaved =
            [this](MenuCommand command, const nlohmann::json& arguments) {
                unsaved_prompt_.ask({.command = command, .arguments = arguments});
            },
        .interactive = [this] { return !automated_ && !scenario_; },
        .choose_mesh_to_import =
            [this] {
                return platform::open_file_dialog(app_.window(), "Import Mesh", mesh_file_filters,
                                                  project_.assets_dir());
            },
        .import_mesh = [this](const std::filesystem::path& path) { return import_mesh_from(path); },
        .choose_environment_to_import =
            [this] {
                return platform::open_file_dialog(app_.window(), "Import Environment",
                                                  environment_file_filters, project_.assets_dir());
            },
        .import_environment =
            [this](const std::filesystem::path& path) { return import_environment_from(path); },
        .new_scene = [this] { return new_scene_action(); },
        .choose_scene_to_open =
            [this] {
                return platform::open_file_dialog(app_.window(), "Load Scene", scene_file_filters,
                                                  scene_dialog_folder());
            },
        .choose_scene_to_save =
            [this] {
                return platform::save_file_dialog(app_.window(), "Save Scene As",
                                                  scene_file_filters, scene_dialog_folder(),
                                                  core::to_utf8(scene_path_.filename()));
            },
        .current_scene_path = [this] { return scene_path_; },
        .load_scene = [this](const std::filesystem::path& path) { return load_scene_from(path); },
        .save_scene = [this](const std::filesystem::path& path) { return save_scene_to(path); },
        .quit =
            [this] {
                quitting_ = true;
                AURORE_LOG_INFO("Editor", "Quit: closing the editor.");
                app_.window().request_close();
                return CommandResult::success("Closing the editor");
            },
        .undo = [this] { return undo_action(); },
        .redo = [this] { return redo_action(); },
        .duplicate = [this] { return duplicate_action(); },
        .delete_selected = [this] { return delete_action(); },
        .rename = [this] { return rename_action(); },
        .select_all = [this] { return select_all_action(); },
        .frame_selected = [this] { return frame_action(); },
        .set_tool =
            [this](kit::GizmoTool tool) {
                tools_.tool = tool;
                switch (tool) {
                case kit::GizmoTool::None:
                    return CommandResult::success("A click only selects");
                case kit::GizmoTool::Move:
                    return CommandResult::success("The handles move");
                case kit::GizmoTool::Rotate:
                    return CommandResult::success("The handles rotate");
                case kit::GizmoTool::Scale:
                    break;
                }
                return CommandResult::success("The handles scale");
            },
        .toggle_local_axes =
            [this] {
                tools_.local_axes = !tools_.local_axes;
                return CommandResult::success(tools_.local_axes
                                                  ? "The handles follow the entity's axes"
                                                  : "The handles follow the world's axes",
                                              nlohmann::json{{"on", tools_.local_axes}});
            },
        .toggle_snap =
            [this] {
                tools_.snap = !tools_.snap;
                return CommandResult::success(tools_.snap ? "The handles go in steps"
                                                          : "The handles move freely",
                                              nlohmann::json{{"on", tools_.snap}});
            },
        .create_empty_entity = [this] { return create_empty_action(); },
        .create_directional_light =
            [this] { return create_light_action(world::LightType::Directional); },
        .create_point_light = [this] { return create_light_action(world::LightType::Point); },
        .create_spot_light = [this] { return create_light_action(world::LightType::Spot); },
        .create_terrain = [this] { return create_terrain_action(); },
        .create_vegetation = [this] { return create_vegetation_action(); },
        .open_palette =
            [this] {
                palette_.open();
                return CommandResult::success();
            },
        .toggle_assets_panel =
            [this] {
                assets_panel_open_ = !assets_panel_open_;
                return CommandResult::success(assets_panel_open_ ? "Assets window shown"
                                                                 : "Assets window hidden",
                                              nlohmann::json{{"open", assets_panel_open_}});
            },
        .toggle_log_panel =
            [this] {
                log_panel_open_ = !log_panel_open_;
                return CommandResult::success(log_panel_open_ ? "Log window shown"
                                                              : "Log window hidden",
                                              nlohmann::json{{"open", log_panel_open_}});
            },
        .set_lit =
            [this](bool lit) {
                view_panel_->set_mode(lit ? ViewMode::Lit : ViewMode::Unlit);
                reset_fog_history_ = true; // what the lit view last accumulated may be old
                return CommandResult::success(lit ? "The view is lit" : "The view is unlit",
                                              nlohmann::json{{"lit", lit}});
            },
        .reset_layout =
            [this] {
                apply_initial_layout_ = true;
                assets_panel_open_ = true;
                log_panel_open_ = true;
                return CommandResult::success("The windows are back in their first arrangement");
            },
        .toggle_show_all_colliders =
            [this] {
                show_all_colliders_ = !show_all_colliders_;
                return CommandResult::success(show_all_colliders_
                                                  ? "Showing every collider"
                                                  : "Showing the selection's collider",
                                              nlohmann::json{{"on", show_all_colliders_}});
            },
        .toggle_half_resolution =
            [this] {
                user_settings_.half_resolution = !user_settings_.half_resolution;
                apply_half_resolution();
                keep_user_settings();
                return CommandResult::success(
                    user_settings_.half_resolution ? "Rendering at half resolution"
                                                   : "Rendering at full resolution",
                    nlohmann::json{{"on", user_settings_.half_resolution}});
            },
        .set_quality =
            [this](scene_renderer::QualityLevel level) { return set_quality_action(level); },
        .play = [this] { return play_action(); },
        .pause =
            [this] {
                play_session_.pause();
                return CommandResult::success("Play paused");
            },
        .step = [this] { return step_action(); },
        .stop = [this] { return stop_action(); },
    };
}

int EditorApp::run() {
    if (startup_scene_.has_value()) {
        const CommandResult opened = load_scene_from(*startup_scene_);
        if (!opened.ok()) {
            AURORE_LOG_ERROR("Editor", "Cannot open the scene given by --scene: {}",
                             opened.message);
            shutdown();
            return 1;
        }
        report(opened);
    }
    std::size_t completed = 0;
    app_.run([this, &completed](float delta_seconds) {
        if (!scenario_) {
            handle_close_request();
            frame(delta_seconds);
            return;
        }
        if (!replay_frame(completed)) {
            app_.window().request_close();
        } else if (++completed == scenario_->frames.size()) {
            app_.window().request_close();
        }
    });
    shutdown();
    return scenario_ && completed != scenario_->frames.size() ? 1 : 0;
}

void EditorApp::handle_close_request() {
    if (!app_.window().should_close() || quitting_) {
        return;
    }
    static_cast<void>(run_command(editor::command_name(MenuCommand::Quit)));
    if (!quitting_) {
        app_.window().cancel_close();
    }
}

bool EditorApp::unsaved_work() const {
    return edit_history_.modified() || !scene_assets_.dirty_materials().empty();
}

void EditorApp::show_unsaved_work() {
    const std::string scene = core::to_utf8(scene_path_.filename());
    const bool unsaved = unsaved_work();
    if (std::string title = editor::window_title(scene, unsaved); title != title_) {
        title_ = std::move(title);
        app_.window().set_title(title_);
    }
    if (const auto answered =
            unsaved_prompt_.draw(scene, scene_assets_.dirty_materials().size(), unsaved)) {
        editor::answer_unsaved(answered->waiting, answered->answer,
                               {.run =
                                    [this](std::string_view name, const nlohmann::json& arguments) {
                                        return run_command(name, arguments);
                                    },
                                .unsaved = [this] { return unsaved_work(); },
                                .playing = play_session_.playing(),
                                .has_file = scene_has_file_});
    }
}

bool EditorApp::replay_frame(std::size_t index) {
    const auto& step = scenario_->frames[index];
    const auto execute = [this, index](std::string_view name, const nlohmann::json& args) {
        const auto result = run_command(name, args);
        if (!result.ok()) {
            AURORE_LOG_ERROR("Scenario", "Frame {}: {} failed: {}", index, name, result.message);
            return false;
        }
        AURORE_LOG_INFO("Scenario", "Frame {}: {}: {}", index, name, result.message);
        return true;
    };
    for (const auto& command : step.commands) {
        if (!execute(command.name, command.args)) {
            return false;
        }
    }
    if (!frame(0.0F, &step)) {
        AURORE_LOG_ERROR("Scenario", "Frame {} failed", index);
        return false;
    }
    const auto save = [&](std::string_view name, std::string_view prefix) {
        const auto path = scenario_->out / std::format("{}-{:05}.png", prefix, index);
        return execute(name, {{"path", core::to_utf8(path)}});
    };
    return (!step.capture || save("capture_view", "frame")) &&
           (!step.capture_window || save("editor.capture", "window"));
}

bool EditorApp::frame(float wall_delta, const ScenarioFrame* step) {
    const auto& input = app_.input().state();
    if (play_capture_.captured()) {
        if (const auto command = editor::captured_command(input)) {
            static_cast<void>(run_command(editor::command_name(*command)));
        }
    }
    // The capture's releases (ADR-0027 section 3): Escape while captured only releases; Pause,
    // Stop, focus loss, minimizing and the window's own release always release.
    const editor::CaptureFrame capture_frame{.playing = play_session_.playing(),
                                             .paused = play_session_.paused(),
                                             .focused = app_.window().has_focus(),
                                             .minimized = app_.window().pixel_size().empty(),
                                             .escape_pressed = input.was_pressed(Key::Escape),
                                             .window_captured = app_.window().cursor_captured()};
    const editor::CaptureRelease released = play_capture_.begin_frame(capture_frame).release;
    if (released != editor::CaptureRelease::None) {
        release_capture(released);
    }

    const int cur_width = app_.window().pixel_size().width;
    const int cur_height = app_.window().pixel_size().height;
    if (cur_width <= 0 || cur_height <= 0) {
        // Minimized: a zero-extent swapchain is invalid (KI-0015), so neither resize nor
        // render. last_width/last_height keep the last real size, so restoring resizes
        // only if the size actually changed. Picking is unavailable until a matching
        // submitted frame exists again.
        invalidate_all_picking();
        // No panels or submission this frame. Never replay a stale edit on restore.
        if (automation_) {
            automation_->drain([](std::string_view, const nlohmann::json&) {
                return CommandResult::refused("Restore the editor window first");
            });
            automation_->finish_frame(false);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        return false;
    }
    if (cur_width != last_width_ || cur_height != last_height_) {
        last_width_ = cur_width;
        last_height_ = cur_height;
        invalidate_all_picking();
        device_->resize_swapchain(cur_width, cur_height);
    }

    const double frame_seconds = scene_clock_.begin_frame(wall_delta);
    const float delta_seconds = static_cast<float>(frame_seconds);
    // Play: one frame of simulation (not while minimized, above, or paused). A backend
    // failure has already stopped Play and restored the authored scene. The actions come from
    // the routed devices (ADR-0027 section 6): keyboard and mouse only while captured, the
    // gamepad while running unless a text field has the keyboard (last frame's ImGui state).
    if (play_session_.playing()) {
        const editor::ActionRouting routing =
            editor::route_actions(play_capture_.captured(), play_session_.playing(),
                                  play_session_.paused(), kit::wants_text());
        const editor::FrameActions frame_actions =
            step ? FrameActions{.keyboard_mouse = {}, .gamepad = {}, .combined = step->actions}
                 : editor::resolve_frame_actions(input, routing, delta_seconds);
        input_panel_model_.add_frame(frame_actions);
        const editor::PlayFrameResult played =
            play_session_.advance(editor_scene_, selection_, frame_seconds, frame_actions.combined);
        if (!played.error.empty()) {
            invalidate_all_picking();
            report(CommandResult::failed(played.error));
            if (scenario_) {
                AURORE_LOG_ERROR("Scenario", "Play failed: {}", played.error);
                return false;
            }
        }
    }

    // What finished loading is used by everything this frame draws.
    editor::simplify_plants(editor_scene_->registry(), scene_assets_);
    residency_.update();
    log_loaded_scene();

    world::propagate_world_transforms(editor_scene_->registry());
    // The time of day turns the sun, on the simulation's clock in Play like the weather.
    const std::optional<double> hour = editor::scene_hour(
        *editor_scene_,
        play_session_.playing() ? std::optional(play_session_.simulation_seconds()) : std::nullopt);
    // The scene's lights for this frame: the panel's count lines and the renderer both use
    // them (the renderer's ignored counts are those of the last rendered frame).
    editor::collect_light_feed(
        editor_scene_->registry(), light_feed_,
        hour.has_value() ? std::optional(world::sun_rotation(*editor_scene_->time_of_day(), *hour))
                         : std::nullopt);
    const ecs::Entity clock_sun =
        light_feed_.turned_sun ? light_feed_.turned_sun->entity : ecs::kNullEntity;
    material_context_.clock_sun = clock_sun;
    terrain_feed_.update(editor_scene_->registry(), terrain_textures_);
    const auto make_light_summary = [&] {
        const scene_renderer::FrameStats& stats = renderer_->frame_stats();
        return editor::LightSummary{
            .directional = light_feed_.directional,
            .point = light_feed_.point,
            .spot = light_feed_.spot,
            .ignored_directional = stats.ignored_directional,
            .ignored_punctual = stats.ignored_punctual,
            .clusters_overflow = stats.clusters_overflow,
            .unusable = light_feed_.unusable,
            .without_shadow =
                editor::light_labels(editor_scene_->registry(), renderer_->spots_without_shadow())};
    };

    // Orbit-camera update (T004b) - gated on the Viewport panel
    // having been hovered *last* frame (one-frame-latency, matching
    // the aspect-ratio read below) so dragging an Inspector/Hierarchy
    // widget never also spins the camera. Mouse delta is computed
    // unconditionally every frame (not just while hovered) so the
    // first hovered frame after entering the viewport doesn't see a
    // large spurious jump from stale deltas.
    const float mouse_x = input.mouse_x();
    const float mouse_y = input.mouse_y();
    // In window units: the same hand motion turns the camera as much on a Retina display.
    const float mouse_scale = app_.window().geometry().pixel_scale();
    const float mouse_dx = (mouse_x - last_mouse_x_) / mouse_scale;
    const float mouse_dy = (mouse_y - last_mouse_y_) / mouse_scale;
    last_mouse_x_ = mouse_x;
    last_mouse_y_ = mouse_y;

    // Suspended while the mouse is captured (ADR-0027 section 6): the hover flag is a frame
    // old.
    const auto pressed = [&input](Key key) { return input.is_down(key) ? 1.0F : 0.0F; };
    const bool typing = kit::wants_text();
    view_control_.update(orbit_state_,
                         {.in_view = !play_capture_.captured() && view_panel_->is_hovered(),
                          .right_down = !play_capture_.captured() &&
                                        input.is_mouse_down(platform::MouseButton::Right),
                          .middle_down = input.is_mouse_down(platform::MouseButton::Middle),
                          .mouse_dx = mouse_dx,
                          .mouse_dy = mouse_dy,
                          .wheel = input.mouse_scroll_delta(),
                          .right = typing ? 0.0F : pressed(Key::D) - pressed(Key::A),
                          .forward = typing ? 0.0F : pressed(Key::W) - pressed(Key::S),
                          .fast = kit::modifiers().shift,
                          .seconds = wall_delta});

    camera_.target = orbit_state_.target;
    camera_.position = orbit_state_.position();

    // Computed before the panel draws below (using last frame's
    // viewport size - a one-frame-latency read on resize, matching the identical,
    // already-accepted precedent) so the gizmo (drawn inside draw_panel(), which
    // must run while the view's window is still current) has a
    // view/projection to manipulate against.
    if (view_panel_->height() > 0) {
        camera_.aspect =
            static_cast<float>(view_panel_->width()) / static_cast<float>(view_panel_->height());
    }
    // While Play runs (paused or not) with a character and an eligible camera, the views
    // render, pick and place gizmos through the follow camera (ADR-0029 section 4), at its
    // display pose (ADR-0030 section 5): blended between its last two tick states while
    // running, the exact tick state while paused or after a Step, so a paused pick or gizmo
    // matches what is drawn. Play never reads or writes the orbit state above, so Stop shows
    // the editor view unchanged. The drop fallback distance follows the camera that renders
    // (the follow camera's boom).
    const std::optional<core::Camera> follow_camera =
        play_session_.display_follow_camera(camera_.aspect);
    const core::Camera view_camera = follow_camera.value_or(camera_);
    const float view_distance =
        follow_camera.has_value() && play_session_.camera_system() != nullptr
            ? std::max(play_session_.camera_system()->boom(), kMinOrbitDistance)
            : orbit_state_.distance;
    const core::Mat4 camera_view = view_camera.view();
    const core::Mat4 camera_projection = core::perspective(
        view_camera.fov_radians, view_camera.aspect, view_camera.near_plane, view_camera.far_plane);

    imgui_platform_->new_frame();
    kit::begin_frame();
    // Both bars before the dockspace, so its area already excludes them.
    std::optional<editor::MenuCommand> menu_command =
        editor::draw_main_menu_bar(current_menu_state());

    const editor::LightSummary light_summary = make_light_summary();
    const std::string light_status = editor::light_count_text(light_summary);
    const std::string light_warning = editor::light_warning_text(light_summary);
    const std::string scene_name =
        core::to_utf8(scene_path_.filename()) + (unsaved_work() ? "*" : "");
    const std::string scene_path = core::to_utf8(scene_path_);
    editor::draw_status_line({.scene = scene_name,
                              .scene_path = scene_path,
                              .unresolved_meshes = editor::count_unresolved_meshes(
                                  editor_scene_->registry(), scene_assets_),
                              .unsaved_materials = scene_assets_.dirty_materials().size(),
                              .lights = light_status,
                              .light_warning = light_warning,
                              .message = status_,
                              .failed = status_failed_});

    const kit::DockNode dock_space = kit::dock_space();
    if (apply_initial_layout_ && editor::apply_default_layout(dock_space)) {
        apply_initial_layout_ = false;
    }
    // The terrain tool (0037:T003a) is on while its switch is, the selection is the drawn
    // terrain and Play is not running (a click then captures the mouse, ADR-0027 section 3).
    const std::optional<ecs::Entity> drawn_terrain =
        world::colliding_terrain(editor_scene_->registry());
    // The plant brush (0038:T004) is on while its switch is, the selection is the scene's
    // vegetation, a terrain is drawn and Play is off (vegetation data is not edited in Play).
    // It takes the views' pointer before the terrain tool when one entity has both.
    const world::VegetationChoice vegetation_choice =
        world::choose_vegetation(editor_scene_->registry());
    const bool plant_tool_on =
        plant_tool_.active && drawn_terrain.has_value() && vegetation_choice.found &&
        selection_.selected(editor_scene_->registry()) == vegetation_choice.entity &&
        !play_session_.playing() && !play_capture_.captured();
    const bool terrain_tool_on =
        !plant_tool_on && terrain_tool_.active && drawn_terrain.has_value() &&
        selection_.selected(editor_scene_->registry()) == *drawn_terrain &&
        !(play_session_.playing() && !play_session_.paused()) && !play_capture_.captured();
    if (!terrain_tool_on && !plant_tool_on) {
        terrain_brush_ring_.clear();
    }
    if (const auto clicked = editor::draw_view_toolbar(current_menu_state(), tools_.steps)) {
        menu_command = clicked;
    }
    const std::span<const ecs::Entity> selected = selection_.all(editor_scene_->registry());
    std::vector<editor::BoxCorners> selection_boxes;
    if (selected.size() > 1) {
        const std::vector<editor::PosedModel> poses = current_poses();
        for (const ecs::Entity entity : selected) {
            if (const auto box = editor::selection_box(editor_scene_->registry(), scene_assets_,
                                                       entity, poses)) {
                selection_boxes.push_back(*box);
            }
        }
    }
    kit::GizmoOptions gizmo = editor::gizmo_options(tools_, kit::modifiers().command);
    if (gizmo.tool == kit::GizmoTool::Rotate && std::ranges::contains(selected, clock_sun)) {
        gizmo.tool = kit::GizmoTool::None; // the time of day turns it
    }
    view_panel_->draw_panel(*editor_scene_, {.all = selected, .boxes = selection_boxes},
                            camera_view, camera_projection, active_history(), show_all_colliders_,
                            editor::editor_mode(current_menu_state()),
                            editor::TerrainToolView{.active = terrain_tool_on || plant_tool_on,
                                                    .brush_ring = terrain_brush_ring_},
                            gizmo);
    if (tools_.steps != user_settings_.snap && !kit::any_item_active()) {
        user_settings_.snap = tools_.steps;
        keep_user_settings();
    }
    const std::optional<editor::TerrainToolPointer> terrain_pointer =
        view_panel_->take_terrain_pointer();
    // Applied before Hierarchy/Inspector and this frame's render so both show
    // the pick immediately; the gizmo target converges by the next UI frame.
    const std::optional<editor::ViewportTexel> texel = view_panel_->take_pick_request();
    // While Play runs, a click in a view captures the mouse instead of picking
    // (ADR-0027 section 3); paused, it picks as before.
    if (texel.has_value() && play_session_.playing() && !play_session_.paused()) {
        if (play_capture_.click_in_view(capture_frame)) {
            const editor::ViewportImageRegion& image = view_panel_->image_region();
            // The interface's units are not pixels on a Retina display.
            const float scale = app_.window().geometry().pixel_scale();
            app_.window().capture_cursor(static_cast<int>(image.min.x * scale),
                                         static_cast<int>(image.min.y * scale),
                                         static_cast<int>((image.max.x - image.min.x) * scale),
                                         static_cast<int>((image.max.y - image.min.y) * scale));
            if (app_.window().cursor_captured()) {
                block_imgui_input(true);
                AURORE_LOG_INFO("Editor", "Mouse captured in {} (Escape releases)",
                                editor::kViewWindow);
            } else {
                play_capture_.capture_failed();
                AURORE_LOG_WARN("Editor", "Mouse capture refused by the window");
            }
        }
    } else if (texel.has_value()) {
        const bool applied = editor::apply_viewport_pick(
            selection_, editor_scene_->registry(), *texel,
            [&](std::uint32_t x, std::uint32_t y, std::uint64_t scene_epoch) {
                return view_panel_->read_pixel(x, y, scene_epoch);
            },
            kit::modifiers().command);
        const ecs::Entity picked = selection_.selected(editor_scene_->registry());
        const auto& image = view_panel_->image_region();
        const std::string selected_text =
            picked == ecs::kNullEntity
                ? "none"
                : std::to_string(picked.index) + ":" + std::to_string(picked.generation);
        AURORE_LOG_INFO("Editor",
                        "{} pick texel ({}, {}) of {}x{} at image origin ({}, {}): {}; "
                        "main entity {} of {} selected",
                        editor::kViewWindow, texel->x, texel->y, image.width, image.height,
                        image.min.x, image.min.y,
                        applied ? "applied" : "unavailable/stale, selection preserved",
                        selected_text, selection_.all(editor_scene_->registry()).size());
    }
    // One frame of the tool: a stroke dabs while the button is held and ends on release (one
    // undo entry, and while Play is paused the collision is rebuilt); the brush outline follows
    // the cursor's hit.
    {
        const std::uint64_t pushes = active_history().pushes();
        const editor::TerrainToolFrame tool_frame = editor::update_terrain_tool(
            terrain_tool_, *editor_scene_, active_history(),
            terrain_pointer ? terrain_pointer->ray : std::nullopt,
            terrain_tool_on && terrain_pointer && terrain_pointer->pressed,
            terrain_tool_on && terrain_pointer && terrain_pointer->down, delta_seconds);
        log_stroke_end(tool_frame.end);
        if (tool_frame.end.heights_changed()) {
            resnap_after(pushes);
            rebuild_play_terrain();
        }
        // The plant brush: a stroke dabs while the button is held and ends on release (one
        // undo entry).
        const editor::PlantToolFrame plant_frame = editor::update_plant_tool(
            plant_tool_, *editor_scene_, active_history(),
            plant_tool_on && terrain_pointer ? terrain_pointer->ray : std::nullopt,
            plant_tool_on && terrain_pointer && terrain_pointer->pressed,
            plant_tool_on && terrain_pointer && terrain_pointer->down);
        log_plant_stroke_end(plant_frame.end);
        terrain_brush_ring_.clear();
        const bool terrain_drawn = drawn_terrain &&
                                   editor_scene_->registry().valid(*drawn_terrain) &&
                                   editor_scene_->registry().has<world::Terrain>(*drawn_terrain);
        if (terrain_drawn) {
            const world::Terrain& terrain =
                editor_scene_->registry().get<world::Terrain>(*drawn_terrain);
            const core::Vec3 translation =
                editor_scene_->registry().get<world::Transform>(*drawn_terrain).position;
            if (terrain_tool_on && tool_frame.hover) {
                terrain_brush_ring_ = editor::terrain_brush_ring(
                    terrain, translation, tool_frame.hover->local, terrain_tool_.settings.radius);
            } else if (plant_tool_on && plant_frame.hover) {
                terrain_brush_ring_ = editor::terrain_brush_ring(
                    terrain, translation,
                    editor::TerrainPoint{.x = plant_frame.hover->x - translation.x,
                                         .z = plant_frame.hover->z - translation.z},
                    plant_tool_.settings.radius);
            }
        }
    }
    const editor::HierarchyActions hierarchy_actions =
        editor::draw_hierarchy_panel(*editor_scene_, selection_, active_history());
    material_context_.edit_refusal =
        editor::play_refusal(play_session_, editor::PlayGuardedAction::EditMaterialAsset);
    material_context_.terrain_refusal =
        editor::play_refusal(play_session_, editor::PlayGuardedAction::EditTerrainData);
    material_context_.vegetation_refusal =
        editor::play_refusal(play_session_, editor::PlayGuardedAction::EditVegetationData);
    // The scene's environment (ADR-0023 section 6): reconcile the GPU build with the scene's
    // value (assignment, load, undo/redo) before its settings show its state.
    environment_state_.sync(*editor_scene_);
    static_cast<void>(current_animation_preview());
    missing_clips_.report(editor_scene_->registry(), scene_assets_);
    editor::draw_inspector_panel(
        *editor_scene_, selection_.all(editor_scene_->registry()), selection_.scene_epoch(),
        active_history(), material_context_,
        {.catalog = database_.catalog(),
         .environment = environment_state_.status(),
         .clock = {.play_hour = play_session_.playing() ? hour : std::nullopt,
                   .has_sun = clock_sun != ecs::kNullEntity}});
    // Before the Assets window: of the tabs that appear in one frame the last one is in front.
    log_panel_.draw(log_panel_open_);
    asset_preview_->begin_frame(database_.catalog());
    asset_browser_panel_.draw(
        database_.catalog(), residency_, [this] { return scene_assets_.rescan_project(); },
        *asset_preview_, assets_panel_open_);
    // A browser asset released over a view image (0023:T004), handled after the panels like
    // the menu commands so a scene change never lands between two panels of one frame.
    if (const auto drop = view_panel_->take_drop_request()) {
        handle_asset_drop(*drop);
    }

    // The Input panel, shown while playing (ADR-0027 section 7).
    if (play_session_.playing()) {
        editor::draw_input_panel(
            editor::InputPanelView{.model = &input_panel_model_,
                                   .last_tick = play_session_.last_tick_actions(),
                                   .captured = play_capture_.captured(),
                                   .paused = play_session_.paused(),
                                   .gamepad_connected = input.gamepad_connected()});
    }

    // The OS dialog of a material texture slot runs here, after the panels, like the menu
    // commands (the Inspector only records the request).
    if (material_context_.texture_pick.has_value()) {
        const editor::TexturePickRequest request = *material_context_.texture_pick;
        material_context_.texture_pick.reset();
        if (std::optional<std::string> refusal = editor::refuse_while_playing(
                play_session_, editor::PlayGuardedAction::EditMaterialAsset)) {
            material_context_.report(false, std::move(*refusal));
        } else if (const std::optional<std::filesystem::path> chosen =
                       platform::open_file_dialog(app_.window(), "Choose Texture",
                                                  texture_file_filters, project_.assets_dir())) {
            const editor::AuthoringResult result = editor::set_material_texture_from_file(
                scene_assets_, active_history(), request.material, request.slot, *chosen);
            material_context_.report(result.ok, result.message);
        }
    }
    // The Terrain entry's file requests (0037:T003) run here too: a height map to import or a
    // layer map's texture (imported into the project like a material slot's).
    if (material_context_.terrain_pick.has_value()) {
        const editor::TerrainPickRequest request = *material_context_.terrain_pick;
        material_context_.terrain_pick.reset();
        std::optional<editor::TerrainAuthoringResult> result;
        if (std::optional<std::string> refusal = editor::refuse_while_playing(
                play_session_, editor::PlayGuardedAction::EditTerrainData)) {
            result = editor::TerrainAuthoringResult{.ok = false, .message = std::move(*refusal)};
        } else if (request.height_map) {
            if (const std::optional<std::filesystem::path> chosen =
                    platform::open_file_dialog(app_.window(), "Import Height Map",
                                               height_map_file_filters, project_.assets_dir())) {
                const std::uint64_t pushes = active_history().pushes();
                result = editor::import_terrain_file(editor_scene_->registry(), active_history(),
                                                     request.entity, *chosen);
                if (result->ok) {
                    resnap_after(pushes);
                }
            }
        } else if (const std::optional<std::filesystem::path> chosen =
                       platform::open_file_dialog(app_.window(), "Choose Terrain Texture",
                                                  texture_file_filters, project_.assets_dir())) {
            const editor::TextureImport imported =
                editor::import_texture_file(scene_assets_, *chosen);
            result = imported.error.empty()
                         ? editor::set_terrain_layer_texture(
                               editor_scene_->registry(), active_history(), request.entity,
                               request.layer, request.map, imported.id)
                         : editor::TerrainAuthoringResult{.ok = false, .message = imported.error};
        }
        if (result.has_value()) {
            if (result->ok) {
                AURORE_LOG_INFO("Editor", "Terrain: {}", result->message);
            } else {
                AURORE_LOG_WARN("Editor", "Terrain: {}", result->message);
            }
            material_context_.report_terrain(result->ok, result->message);
        }
    }
    // The menu item or toolbar button chosen this frame runs after the panels, so a scene
    // replacement never lands between two panels of one frame. Re-evaluated against the current
    // state: a panel above may have changed history or selection.
    if (menu_command.has_value()) {
        static_cast<void>(run_command(editor::command_name(*menu_command)));
    }
    // The Hierarchy header's Undo/Redo/Create buttons run the same commands, after the panels.
    if (hierarchy_actions.command.has_value()) {
        static_cast<void>(run_command(editor::command_name(*hierarchy_actions.command)));
    }

    if (hierarchy_actions.frame_selected) {
        static_cast<void>(run_command(editor::command_name(editor::MenuCommand::FrameSelected)));
    }
    // The keys, after every widget had its turn with them. The key that gave the mouse back does
    // nothing else.
    if (released == editor::CaptureRelease::None) {
        if (const auto command = editor::pressed_command(play_session_.playing())) {
            static_cast<void>(run_command(editor::command_name(*command)));
        }
    }
    if (const auto command = palette_.draw(commands_)) {
        static_cast<void>(run_command(*command));
    }
    show_unsaved_work();

    if (automation_) {
        automated_ = true;
        automation_->drain([this](std::string_view name, const nlohmann::json& arguments) {
            return run_command(name, arguments);
        });
        automated_ = false;
    }
    kit::end_frame();

    // The view's CPU frame stage (draw list, camera at the extent actually rendered, lights),
    // before the GPU frame. A hidden view renders nothing; a scenario's has no image region in its
    // first frame, but renders all the same.
    const bool view_rendered = scenario_ ? view_panel_->width() > 0 : view_panel_->is_visible();
    const editor::ViewMode view_mode = view_panel_->mode();
    core::Mat4 render_view = camera_view;
    core::Mat4 render_projection = camera_projection;
    if (view_rendered) {
        core::Camera render_camera = view_camera;
        render_camera.aspect =
            static_cast<float>(view_panel_->width()) / static_cast<float>(view_panel_->height());
        render_view = render_camera.view();
        render_projection = core::perspective(render_camera.fov_radians, render_camera.aspect,
                                              render_camera.near_plane, render_camera.far_plane);
        // Play's moved roots and their children draw at their display poses (ADR-0030
        // section 5); the registry keeps the tick state for everything else.
        display_world_.rebuild(editor_scene_->registry(), play_session_.display_poses(),
                               play_session_.display_alpha());
        editor::collect_scene_draws(editor_scene_->registry(), scene_assets_, view_mode,
                                    draw_material_, error_draw_material_, draw_list_,
                                    &display_world_);
        const std::vector<editor::PosedModel> poses = current_poses();
        editor::pose_scene_draws(editor_scene_->registry(), scene_assets_, poses, draw_list_,
                                 skinned_meshes_);
        editor::append_light_marker_draws(editor_scene_->registry(), scene_assets_,
                                          render_camera.position, draw_material_, draw_list_,
                                          light_feed_.turned_sun);
        scene_renderer::EnvironmentFrame environment_frame =
            environment_state_.frame(*editor_scene_);
        environment_frame.background =
            editor::background_for_view(view_mode, environment_frame.background);
        const std::optional<aurore::lighting::AtmosphereSettings> atmosphere =
            editor::atmosphere_settings_for(*editor_scene_);
        // The weather, which Play's sequence changes on the simulation's clock.
        const editor::SceneAir air = editor::scene_air(
            *editor_scene_, play_session_.playing()
                                ? std::optional(play_session_.simulation_seconds())
                                : std::nullopt);
        const std::optional<aurore::lighting::FogSettings> fog = editor::fog_settings_for(air);
        const std::optional<aurore::lighting::CloudSettings> clouds =
            editor::cloud_settings_for(air);
        scene_renderer::ParticleInput particles = editor::particle_input_for(air);
        if (editor_scene_->clouds() != last_clouds_ || editor_scene_->fog() != last_fog_ ||
            editor_scene_->weather() != last_weather_) {
            last_clouds_ = editor_scene_->clouds();
            last_fog_ = editor_scene_->fog();
            last_weather_ = editor_scene_->weather();
            reset_fog_history_ = true;
        }
        // The stored plants, culled and drawn on the GPU (0038:T003).
        // The renderer's clock: the editor's outside Play, the Play clock in it (0038:T003a).
        const double scene_seconds = play_session_.playing()
                                         ? scene_clock_.seconds(play_session_.simulation_seconds())
                                         : scene_clock_.seconds();
        // The grass parts around the character in Play (ADR-0037 section 6, 0038:T003b), and leaves
        // rise beside it (ADR-0056 Decision 5).
        const ecs::Entity character = play_session_.character_entity();
        if (play_session_.playing() && editor_scene_->registry().valid(character) &&
            editor_scene_->registry().has<world::Transform>(character) &&
            editor_scene_->registry().has<world::CharacterController>(character)) {
            const core::Vec3 feet =
                editor_scene_->registry().get<world::Transform>(character).position;
            grass_trail_.record(
                feet.x, feet.z,
                editor_scene_->registry().get<world::CharacterController>(character).radius,
                scene_seconds);
            particles.feet_height = feet.y;
        } else {
            grass_trail_.reset();
        }
        const std::vector<scene_renderer::GrassPusher> grass_pushers =
            grass_trail_.pushers(scene_seconds);
        particles.pushers = grass_pushers;
        // The stored plants, culled and drawn on the GPU (0038:T003), and the grass.
        const scene_renderer::VegetationInput* vegetation = vegetation_feed_.update(
            editor_scene_->registry(), scene_assets_, view_mode, draw_material_,
            error_draw_material_, air.wind,
            editor::GrassFrame{.material = grass_draw_material_, .pushers = grass_pushers});
        particles.restart = std::exchange(restart_particles_, false);
        const std::optional<aurore::lighting::NightSky> night =
            hour.has_value()
                ? std::optional(editor::night_sky_at(*editor_scene_->time_of_day(), *hour))
                : std::nullopt;
        renderer_->begin_frame(scene_renderer::FrameInput{
            .camera = render_camera,
            .render_width = static_cast<std::uint32_t>(view_panel_->width()),
            .render_height = static_cast<std::uint32_t>(view_panel_->height()),
            .lights = light_feed_.lights,
            .spot_shadows = editor::spot_shadows_for_view(view_mode, light_feed_.spot_shadows),
            .draws = draw_list_,
            .skinned = skinned_meshes_,
            .materials = residency_.material_table().records(),
            .terrain = terrain_feed_.input(view_mode),
            .vegetation = vegetation,
            .shadows_enabled = editor::shadows_for_view(view_mode, light_feed_.sun_casts_shadows),
            // The orbit view keeps the 100 m background fog of its former far plane; Play's
            // follow camera fogs it to its authored far plane, as before (ADR-0036 section 4).
            .background_fog_distance =
                follow_camera.has_value() ? 0.0F : editor::kEditorBackgroundFogDistance,
            .environment = environment_frame,
            .ev100 = editor_scene_->exposure().ev100,
            .adaptive_exposure = editor::adaptive_exposure_for(editor_scene_->exposure()),
            .atmosphere = atmosphere.has_value() ? &*atmosphere : nullptr,
            .night = night.has_value() ? &*night : nullptr,
            .fog = fog.has_value() ? &*fog : nullptr,
            .clouds = clouds.has_value() ? &*clouds : nullptr,
            .particles = &particles,
            .reset_fog_history = std::exchange(reset_fog_history_, false),
            .time_seconds = scene_seconds,

            .sky_background = editor::background_for_view(view_mode, true),
            .debug_heatmap = step && step->heatmap,
            .debug_cover = step && step->cover,
        });
        // A mesh without an attribute stream is not drawn (ADR-0020 section 3); say so once
        // per change rather than every frame.
        const std::uint32_t skipped_draws = renderer_->frame_stats().draws_skipped;
        if (skipped_draws != last_skipped_draws_) {
            AURORE_LOG_WARN("Editor", "{} mesh draw(s) skipped: no normal/UV attribute stream",
                            skipped_draws);
            last_skipped_draws_ = skipped_draws;
        }
        // Ignored lights (a second sun, more lights than the array or a cluster holds) and skipped
        // ones are logged once per change, like the skipped draws above.
        const std::string light_warning_now = editor::light_warning_text(make_light_summary());
        if (light_warning_now != last_light_warning_) {
            if (!light_warning_now.empty()) {
                AURORE_LOG_WARN("Editor", "Lights: {}", light_warning_now);
            }
            last_light_warning_ = light_warning_now;
        }
    }

    asset_preview_->prepare_frame();
    // ImGui's texture requests and the translated draws, before the frame records (a texture
    // creation must not run inside render_frame).
    ui_renderer_->prepare();
    const bool submitted = device_->render_frame([&](rhi::CommandList& cmd) {
        transients_->begin_frame();
        // The preview image (at most one) before the view's passes; its renderer has its own frame
        // state.
        asset_preview_->record(cmd, *transients_);
        view_panel_->render(cmd, *transients_, view_rendered ? renderer_.get() : nullptr,
                            render_view, render_projection, selection_.scene_epoch(),
                            view_distance);

        cmd.begin_rendering(kit::linear(kit::style().window).data());
        ui_renderer_->record(cmd);
        cmd.end_rendering();
    });
    asset_preview_->finish_frame(submitted);
    view_panel_->finish_frame(submitted);
    if (automation_) {
        automation_->finish_frame(submitted);
    }
    return submitted;
}

void EditorApp::shutdown() {
    automation_.reset();
    // Closing never leaves the cursor trapped or hidden (the window also releases on close).
    if (play_capture_.captured()) {
        release_capture(editor::CaptureRelease::WindowLost);
    }
    // Quitting while playing stops first: the authored scene is restored (ADR-0026 section 6).
    static_cast<void>(play_session_.stop(editor_scene_, selection_));

    // Edited materials are written by File > Save (ADR-0021 section 9); one that the user or a
    // command dropped is reported here.
    if (const std::vector<std::string> unsaved = editor::dirty_material_labels(scene_assets_);
        !unsaved.empty()) {
        for (const std::string& label : unsaved) {
            AURORE_LOG_WARN("Editor", "Exiting with an unsaved material edit: {}", label);
        }
    }
    device_->wait_idle();
    view_panel_.reset(); // removes its image token: before the UI renderer below.
    // Its image tokens and images go before the UI renderer and the device (and the manager whose
    // transient scope it may hold).
    asset_preview_.reset();
    device_->destroy_buffer(index_buffer_);
    device_->destroy_buffer(attribute_buffer_);
    device_->destroy_buffer(vertex_buffer_);
    for (const rhi::BufferHandle buffer : marker_buffers_) {
        device_->destroy_buffer(buffer);
    }
    device_->destroy_texture(white_texture_);
    renderer_.reset();
    transients_.reset();

    // ImGui's textures, the UI buffers and pipeline (deferred by the device), before the context.
    ui_renderer_.reset();
    imgui_platform_.reset();
    kit::destroy_context();

    AURORE_LOG_INFO("Editor", "Editor exiting cleanly.");
}

} // namespace aurore::editor
