// The editor's direct opaque viewport pass writes color and full Entity IDs
// together (ADR-0017). Viewport metadata is published only after actual frame
// submission; an admitted image-local left click reads those pixels before the
// next overwrite and applies the result to the one shared SelectionState.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <aurore/assets/asset_manager.hpp>
#include <aurore/core/camera.hpp>
#include <aurore/core/logging.hpp>
#include <aurore/ecs/components.hpp>
#include <aurore/ecs/view.hpp>
#include <aurore/materials/material_instance.hpp>
#include <aurore/platform/application.hpp>
#include <aurore/platform/file_dialog.hpp>
#include <aurore/rhi/device.hpp>
#include <aurore/rhi/vulkan_native_handles.hpp>
#include <aurore/scene/scene.hpp>
#include <aurore/scene/terrain.hpp>
#include <aurore/scene/vegetation.hpp>
#include <aurore/scene/world_transform.hpp>
#include <aurore/scene_renderer/scene_renderer.hpp>

// ImGuizmo.h requires imgui.h's types (ImDrawList, ImVec2, etc.) to
// already be visible - clang-format's include-sorting would otherwise
// alphabetize ImGuizmo.h before imgui.h and break the build.
// clang-format off
#include <imgui.h>
#include <ImGuizmo.h>
// clang-format on
#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <imgui_impl_vulkan.h>
#include <imgui_impl_win32.h>
#include <memory>
#include <optional>
#include <shellapi.h>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "asset_browser_panel.hpp"
#include "asset_import.hpp"
#include "asset_preview.hpp"
#include "asset_resolution.hpp"
#include "builtin_assets.hpp"
#include "builtin_cube.hpp"
#include "demo_color.hpp"
#include "demo_scene.hpp"
#include "display_world.hpp"
#include "dock_layout.hpp"
#include "dock_settings.hpp"
#include "edit_history.hpp"
#include "editor_args.hpp"
#include "entity_ops.hpp"
#include "environment_authoring.hpp"
#include "environment_import.hpp"
#include "environment_panel.hpp"
#include "environment_state.hpp"
#include "frame_selection.hpp"
#include "hierarchy_panel.hpp"
#include "input_panel.hpp"
#include "inspector_panel.hpp"
#include "light_feed.hpp"
#include "light_marker.hpp"
#include "material_authoring.hpp"
#include "menu_bar.hpp"
#include "placement.hpp"
#include "play_input.hpp"
#include "play_session.hpp"
#include "preview_geometry.hpp"
#include "scene_draws.hpp"
#include "scene_io_panel.hpp"
#include "selection_state.hpp"
#include "sky_panel.hpp"
#include "terrain_authoring.hpp"
#include "terrain_feed.hpp"
#include "terrain_sculpt.hpp"
#include "vegetation_authoring.hpp"
#include "vegetation_feed.hpp"
#include "viewport_panel.hpp"
#include "viewport_pick.hpp"

// Per imgui_impl_win32.h's own instructions: this is intentionally not
// declared in the header (to avoid it dragging <windows.h> into every
// consumer) - copied here since this file already includes <windows.h>
// for its own Win32-bridging purposes.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam,
                                                             LPARAM lParam);

using aurore::platform::Application;
using aurore::platform::Key;
using aurore::platform::WindowDesc;
namespace rhi = aurore::rhi;
namespace core = aurore::core;
namespace ecs = aurore::ecs;
namespace scene = aurore::scene;
namespace editor = aurore::editor;
namespace platform = aurore::platform;
namespace assets = aurore::assets;
namespace scene_renderer = aurore::scene_renderer;

namespace {

// The process arguments after the program name, as UTF-8 (the wide command line is the lossless
// source on Windows; argv would be ANSI).
std::vector<std::string> command_line_arguments() {
    std::vector<std::string> args;
    int count = 0;
    wchar_t** wide = CommandLineToArgvW(GetCommandLineW(), &count);
    if (wide == nullptr) {
        // Silently ignoring the arguments would open the default project instead of the one asked
        // for; report through the caller's project error path.
        throw std::runtime_error("the command line could not be read");
    }
    for (int i = 1; i < count; ++i) {
        args.push_back(editor::scene_path_to_text(std::filesystem::path(wide[i])));
    }
    LocalFree(wide);
    return args;
}

} // namespace

int main() {
    aurore::core::Log::init();
    AURORE_LOG_INFO("Editor", "Starting Aurore editor (Milestone M12, Phase 11a).");

    // The project (ADR-0019 section 1): `--project <dir>` or the committed default. A bad
    // argument or project is a clear error before any window or GPU work exists.
    assets::Project project;
    try {
        const std::vector<std::string> args = command_line_arguments();
        const editor::EditorArgs parsed = editor::parse_editor_args(args);
        project = assets::load_project(
            parsed.project_dir.value_or(std::filesystem::path(AURORE_DEFAULT_PROJECT_DIR)));
    } catch (const std::invalid_argument& ex) {
        AURORE_LOG_ERROR("Editor", "{}; {}", ex.what(), editor::editor_usage());
        return 2;
    } catch (const std::exception& ex) {
        AURORE_LOG_ERROR("Editor", "Cannot open the project: {}", ex.what());
        return 1;
    }
    AURORE_LOG_INFO("Editor", "Project '{}' at {}", project.name,
                    editor::scene_path_to_text(project.root));

    WindowDesc win_desc;
    win_desc.width = 1600;
    win_desc.height = 900;
    win_desc.title = "Aurore Editor";

    Application app(win_desc);

    rhi::DeviceDesc device_desc{};
    device_desc.native_window_handle = app.window().native_handle();
    device_desc.width = app.window().width();
    device_desc.height = app.window().height();
    device_desc.enable_validation = true;

    auto device = rhi::Device::create(device_desc);

    // One AssetManager per process, bound to the one open project (ADR-0019 section 1). It is
    // created before any GPU content so a project whose Assets/ cannot be read fails here with
    // nothing but the device to tear down.
    assets::AssetManager asset_manager(*device);
    try {
        asset_manager.open_project(project);
    } catch (const std::exception& ex) {
        AURORE_LOG_ERROR("Editor", "Cannot open the project: {}", ex.what());
        return 1;
    }
    // The one scene renderer draws both views (ADR-0020): lit pipelines for the viewport
    // images' formats, light culling and instance buffers. Its shaders are built next to it.
    scene_renderer::SceneRendererDesc renderer_desc{};
    renderer_desc.color_format = editor::kViewportColorFormat;
    renderer_desc.entity_id_output = true;
    // The optional visible environment (ADR-0023 section 7): the Renderer tab only; a preview
    // renderer never creates this pipeline.
    renderer_desc.environment_background = true;
    std::unique_ptr<scene_renderer::SceneRenderer> renderer;
    try {
        renderer = std::make_unique<scene_renderer::SceneRenderer>(*device, renderer_desc);
    } catch (const std::exception& ex) {
        AURORE_LOG_ERROR("Editor", "Cannot create the scene renderer: {}", ex.what());
        return 1;
    }

    // The default shading inputs of every editor draw without a material reference
    // (ADR-0020 section 4, ADR-0021 section 6): the entity's DemoColor is the albedo, tinting a
    // 1x1 white texture; roughness/metallic are the fixed defaults below (a mid-rough dielectric,
    // close to lighting_demo's 0.45/0). An entity with a MaterialRef draws that material instead.
    const rhi::Texture white_texture =
        device->create_texture_from_file(std::filesystem::path(AURORE_EDITOR_WHITE_TEXTURE));
    if (!white_texture.valid()) {
        AURORE_LOG_ERROR("Editor", "Cannot load the default white texture {}",
                         AURORE_EDITOR_WHITE_TEXTURE);
        return 1;
    }
    constexpr float kDefaultRoughness = 0.5F;
    constexpr float kDefaultMetallic = 0.0F;
    aurore::materials::MaterialParams default_material_params{};
    default_material_params.roughness = kDefaultRoughness;
    default_material_params.metallic = kDefaultMetallic;
    const aurore::materials::MaterialInstance default_material(*device, rhi::PipelineHandle{},
                                                               default_material_params);
    const editor::DrawMaterial draw_material{.material_index = default_material.material_index(),
                                             .bindless_texture_index =
                                                 white_texture.bindless_index};
    // The error material of an unresolved MaterialRef (ADR-0021 section 6): an opaque magenta,
    // rough dielectric created once, so the geometry stays visible and pickable; the reference
    // itself is kept and saved unchanged.
    aurore::materials::MaterialParams error_material_params{};
    error_material_params.albedo[0] = 1.0F;
    error_material_params.albedo[1] = 0.0F;
    error_material_params.albedo[2] = 1.0F;
    error_material_params.roughness = 0.8F;
    error_material_params.metallic = 0.0F;
    const aurore::materials::MaterialInstance error_material(*device, rhi::PipelineHandle{},
                                                             error_material_params);
    const editor::DrawMaterial error_draw_material{
        .material_index = error_material.material_index(),
        .bindless_texture_index = white_texture.bindless_index};
    // The procedural grass's material (0038:T003b): a rough green dielectric that lets the sun
    // through like the leaves; each blade tints it with its colour variation.
    aurore::materials::MaterialParams grass_material_params{};
    grass_material_params.albedo[0] = 0.22F;
    grass_material_params.albedo[1] = 0.42F;
    grass_material_params.albedo[2] = 0.10F;
    grass_material_params.roughness = 0.85F;
    grass_material_params.metallic = 0.0F;
    grass_material_params.flags = aurore::materials::kMaterialFlagTranslucency;
    grass_material_params.translucency = 0.35F;
    const aurore::materials::MaterialInstance grass_material(*device, rhi::PipelineHandle{},
                                                             grass_material_params);
    const editor::DrawMaterial grass_draw_material{
        .material_index = grass_material.material_index(),
        .bindless_texture_index = white_texture.bindless_index};

    const rhi::vulkan::NativeHandles native = rhi::vulkan::native_handles(*device);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    // Image/gizmo drags edit scene content; title bars and tabs still move panels.
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    ImGui::StyleColorsDark();
    // Only a genuinely fresh settings state gets the initial dock arrangement; any
    // existing imgui.ini (even a floating-only one) is a user layout, left untouched.
    bool apply_initial_layout =
        editor::dock_settings_are_fresh(io.IniFilename != nullptr ? io.IniFilename : "");

    // While the mouse is captured in Play, ImGui gets no mouse or keyboard message (ADR-0027
    // section 6); the platform still records them for the actions, Escape and Ctrl+P.
    bool imgui_input_blocked = false;
    app.window().set_message_hook([&imgui_input_blocked](void* hwnd, std::uint32_t msg,
                                                         std::uintptr_t wparam,
                                                         std::intptr_t lparam) -> bool {
        const bool input_message = (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) ||
                                   (msg >= WM_KEYFIRST && msg <= WM_KEYLAST);
        if (imgui_input_blocked && input_message) {
            return false;
        }
        const LRESULT result = ImGui_ImplWin32_WndProcHandler(
            static_cast<HWND>(hwnd), static_cast<UINT>(msg), static_cast<WPARAM>(wparam),
            static_cast<LPARAM>(lparam));
        return result != 0;
    });

    ImGui_ImplWin32_Init(app.window().native_handle());
    io.BackendFlags &= ~ImGuiBackendFlags_PlatformHasViewports;

    VkFormat color_format = native.swapchain_color_format;

    ImGui_ImplVulkan_InitInfo init_info{};
    init_info.ApiVersion = VK_API_VERSION_1_3;
    init_info.Instance = native.instance;
    init_info.PhysicalDevice = native.physical_device;
    init_info.Device = native.device;
    init_info.QueueFamily = native.queue_family_index;
    init_info.Queue = native.graphics_queue;
    // The editor's own sets (the view panels) plus one per cached thumbnail and the pane.
    constexpr std::uint32_t kEditorImGuiSets = 16;
    init_info.DescriptorPoolSize = kEditorImGuiSets + editor::AssetPreview::kImGuiDescriptorSets;
    init_info.MinImageCount = 2;
    init_info.ImageCount = native.swapchain_image_count;
    init_info.UseDynamicRendering = true;
    init_info.PipelineInfoMain.PipelineRenderingCreateInfo.sType =
        VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR;
    init_info.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    init_info.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &color_format;
    ImGui_ImplVulkan_Init(&init_info);

    // The built-in cube: 24 vertices with per-face normals in the same position + attribute
    // stream form as an imported mesh (builtin_cube.hpp; the scene renderer draws no mesh
    // without an attribute stream), uploaded once.
    const editor::BuiltinCubeGeometry& cube_geometry = editor::builtin_cube_geometry();
    const auto create_cube_buffer = [&](rhi::BufferUsage usage, const void* data,
                                        std::size_t size) {
        rhi::BufferDesc buffer_desc{};
        buffer_desc.size = size;
        buffer_desc.usage = usage | rhi::BufferUsage::TransferDst;
        buffer_desc.memory = rhi::MemoryUsage::GpuOnly;
        const rhi::BufferHandle buffer = device->create_buffer(buffer_desc);
        device->upload_buffer_data(buffer, 0, data, size);
        return buffer;
    };
    const rhi::BufferHandle vertex_buffer =
        create_cube_buffer(rhi::BufferUsage::VertexBuffer, cube_geometry.positions.data(),
                           sizeof(cube_geometry.positions));
    const rhi::BufferHandle attribute_buffer =
        create_cube_buffer(rhi::BufferUsage::VertexBuffer, cube_geometry.attributes.data(),
                           sizeof(cube_geometry.attributes));
    const rhi::BufferHandle index_buffer = create_cube_buffer(
        rhi::BufferUsage::IndexBuffer, cube_geometry.indices.data(), sizeof(cube_geometry.indices));

    // The cube's already-uploaded buffers are adopted as a BUILT-IN mesh asset under a
    // fixed, well-known id (AssetManager::register_builtin_mesh, ADR-0019 section 2; this cube
    // has no source glTF file to import from) so every entity can reference it the same way a
    // real imported mesh is referenced (an assets::AssetId, ecs::MeshRenderer::mesh) and a saved
    // scene's cube references resolve again after a relaunch.
    // Local bounds are the cube's vertex extents (+-0.5) so Frame Selected can fit a built-in
    // entity the same way it fits an imported one.
    const assets::AssetId cube_mesh = editor::builtin_cube_id();
    constexpr float kCubeHalf = editor::kBuiltinCubeHalfExtent;
    asset_manager.register_builtin_mesh(
        cube_mesh, assets::MeshAsset{
                       .vertex_buffer = vertex_buffer,
                       .index_buffer = index_buffer,
                       .index_count = static_cast<std::uint32_t>(editor::kBuiltinCubeIndexCount),
                       .bounds = {.min = {-kCubeHalf, -kCubeHalf, -kCubeHalf},
                                  .max = {kCubeHalf, kCubeHalf, kCubeHalf},
                                  .valid = true},
                       .attribute_buffer = attribute_buffer,
                   });

    // The light markers' meshes (ADR-0020 section 7): built-in like the cube, drawn by the editor
    // only (never saved in a scene). Their buffers are destroyed with the cube's at exit.
    std::vector<rhi::BufferHandle> marker_buffers;
    const auto register_marker_mesh = [&](assets::AssetId id,
                                          const editor::MarkerGeometry& geometry) {
        const rhi::BufferHandle positions =
            create_cube_buffer(rhi::BufferUsage::VertexBuffer, geometry.positions.data(),
                               geometry.positions.size() * sizeof(geometry.positions[0]));
        const rhi::BufferHandle attributes =
            create_cube_buffer(rhi::BufferUsage::VertexBuffer, geometry.attributes.data(),
                               geometry.attributes.size() * sizeof(geometry.attributes[0]));
        const rhi::BufferHandle indices =
            create_cube_buffer(rhi::BufferUsage::IndexBuffer, geometry.indices.data(),
                               geometry.indices.size() * sizeof(geometry.indices[0]));
        marker_buffers.insert(marker_buffers.end(), {positions, attributes, indices});
        asset_manager.register_builtin_mesh(
            id,
            assets::MeshAsset{.vertex_buffer = positions,
                              .index_buffer = indices,
                              .index_count = static_cast<std::uint32_t>(geometry.indices.size()),
                              .bounds = geometry.bounds,
                              .attribute_buffer = attributes});
    };
    register_marker_mesh(editor::builtin_point_marker_id(), editor::point_marker_geometry());
    register_marker_mesh(editor::builtin_directional_marker_id(),
                         editor::directional_marker_geometry());
    // The preview sphere and quad (ADR-0022 section 2): session-only like the markers, with
    // UVs and tangents so a material preview shows its maps.
    register_marker_mesh(editor::builtin_preview_sphere_id(), editor::preview_sphere_geometry());
    register_marker_mesh(editor::builtin_preview_quad_id(), editor::preview_quad_geometry());

    // The demo scene's imported mesh: `sphere.glb` is committed in the default Sandbox project
    // (0020:T001 moved it from assets/ with the same AssetId) and found through the project's
    // catalog, not loaded by a hardcoded path. A project without it simply gets no sphere. It is
    // a CC0 sphere, deliberately visually distinct from every other entity in the demo scene (all
    // cubes), so a screenshot alone makes "this is a real imported mesh" legible.
    const std::optional<assets::AssetId> sphere_mesh = asset_manager.resolve_path("sphere.glb");
    if (!sphere_mesh.has_value()) {
        AURORE_LOG_INFO("Editor", "The project has no sphere.glb; the demo scene has no sphere");
    }

    // Hardcoded scene (T003 - the editor doesn't yet load a real scene
    // file; T005 adds load/save UI): a small parent/child hierarchy,
    // mirroring samples/scene_demo's fixture so the viewport has
    // something non-trivial to render/hierarchy panel (T004) has
    // something non-trivial to display.
    auto editor_scene = std::make_unique<scene::Scene>();
    editor::SelectionState selection;
    // Owned by Main beside the scene and selection; cleared when a scene load commits. The
    // editing surfaces record into it in the next task (0019:T005).
    editor::EditHistory edit_history;
    // Replays of material edits (undo/redo) go through the resident materials (ADR-0021 section
    // 9); `material_context` is the state the Inspector's Material entry shares with this file.
    editor::AssetMaterialApplier material_applier(asset_manager);
    edit_history.set_material_applier(&material_applier);
    editor::MaterialInspectorContext material_context(asset_manager);
    // The terrain tool mode (0037:T003a): its switch and brush, edited in the Inspector, and the
    // stroke in progress. A stroke is finished before anything replaces its scene or history.
    editor::TerrainToolState terrain_tool;
    material_context.terrain_tool = &terrain_tool;
    std::vector<core::Vec3> terrain_brush_ring;
    // The plant brush (0038:T004): Add and Erase strokes over the drawn terrain on the scene's
    // vegetation, one undo entry each, finished like a sculpt stroke.
    editor::PlantToolState plant_tool;
    material_context.plant_tool = &plant_tool;
    // Ties the scene's environment to the GPU build and the renderer (0024:T004).
    editor::EnvironmentState environment_state(*device, asset_manager);
    // Play mode (ADR-0026): while playing, `editor_scene` holds the runtime copy and the session
    // parks the authored scene. Declared after the scene slot so it goes first; it is stopped
    // (the authored scene restored) before the frame loop's owners are torn down.
    editor::PlaySession play_session;
    // The volumetric fog's temporal history is dropped when the scene changes under the camera (a
    // load, Play start and Stop; ADR-0034 section 5). Its noise drifts, and the plants bend, on the
    // scene clock: the editor's clock outside Play, and in Play the editor's clock at Play start
    // plus the simulation time, so Pause and Step hold them (ADR-0037 section 5, 0038:T003a).
    bool reset_fog_history = true;
    const auto scene_clock_start = std::chrono::steady_clock::now();
    const auto editor_seconds = [scene_clock_start] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - scene_clock_start)
            .count();
    };
    double play_clock_origin = 0.0;
    // Every authoring path records into the active history: the Play history while playing (edits
    // on the runtime copy, discarded at Stop), the authored one otherwise (ADR-0026 section 3).
    const auto active_history = [&]() -> editor::EditHistory& {
        return play_session.active_history(edit_history);
    };
    // Play input (ADR-0027 sections 3, 6 and 7): click-to-capture, the release rules and the
    // Input panel's model, all ImGui-free (play_input.hpp).
    editor::PlayMouseCapture play_capture;
    editor::InputPanelModel input_panel_model;
    const auto block_imgui_input = [&](bool blocked) {
        constexpr ImGuiConfigFlags kCapturedFlags = ImGuiConfigFlags_NoMouse |
                                                    ImGuiConfigFlags_NoKeyboard |
                                                    ImGuiConfigFlags_NoMouseCursorChange;
        imgui_input_blocked = blocked;
        // The capturing click's button-up never reaches ImGui while blocked: no button stays held.
        ImGuiIO& io = ImGui::GetIO();
        for (int button = 0; button < ImGuiMouseButton_COUNT; ++button) {
            io.AddMouseButtonEvent(button, false);
        }
        if (blocked) {
            ImGui::GetIO().ConfigFlags |= kCapturedFlags;
        } else {
            ImGui::GetIO().ConfigFlags &= ~kCapturedFlags;
        }
    };
    const auto release_capture = [&](editor::CaptureRelease reason) {
        app.window().release_cursor();
        block_imgui_input(false);
        AURORE_LOG_INFO("Editor", "Mouse released: {}", editor::capture_release_text(reason));
    };
    ecs::Entity root = editor_scene->registry().create();
    editor_scene->registry().emplace<ecs::Transform>(root,
                                                     ecs::Transform{.scale = {1.2F, 1.2F, 1.2F}});

    ecs::Entity child_x = editor_scene->registry().create();
    editor_scene->registry().emplace<ecs::Transform>(
        child_x, ecs::Transform{.position = {2.0F, 0.0F, 0.0F}, .scale = {0.5F, 0.5F, 0.5F}});
    editor_scene->set_parent(child_x, root);

    ecs::Entity child_y = editor_scene->registry().create();
    editor_scene->registry().emplace<ecs::Transform>(
        child_y, ecs::Transform{.position = {0.0F, 2.0F, 0.0F}, .scale = {0.5F, 0.5F, 0.5F}});
    editor_scene->set_parent(child_y, root);

    // The real imported mesh - a root entity of its own, off to one side so it doesn't overlap
    // the cube hierarchy. The source glTF's own geometry is authored in tiny CAD units (this
    // specific asset's sphere radius is ~0.001 units, confirmed by inspecting its accessor
    // min/max directly - not assumed) rather than this project's usual ~1-unit scale, hence the
    // unusually large Transform::scale below to make it visible at the same camera distance as
    // the cube hierarchy.
    if (sphere_mesh.has_value()) {
        const ecs::Entity sphere = editor_scene->registry().create();
        editor_scene->registry().emplace<ecs::Transform>(
            sphere,
            ecs::Transform{.position = {-3.0F, 0.0F, 0.0F}, .scale = {800.0F, 800.0F, 800.0F}});
        editor_scene->registry().emplace<ecs::MeshRenderer>(
            sphere, ecs::MeshRenderer{.mesh = *sphere_mesh, .first_index = 0});
        editor_scene->registry().emplace<editor::DemoColor>(
            sphere, editor::DemoColor{.r = 0.9F, .g = 0.7F, .b = 0.2F});
    }

    editor::attach_default_renderables(editor_scene->registry(), cube_mesh);
    editor_scene->registry().get<editor::DemoColor>(root) = {.r = 0.9F, .g = 0.3F, .b = 0.3F};
    editor_scene->registry().get<editor::DemoColor>(child_x) = {.r = 0.3F, .g = 0.9F, .b = 0.3F};
    editor_scene->registry().get<editor::DemoColor>(child_y) = {.r = 0.3F, .g = 0.3F, .b = 0.9F};
    // The demo scene goes through the same resolution as a loaded one (loads the sphere).
    static_cast<void>(editor::resolve_mesh_references(editor_scene->registry(), asset_manager));

    // The demo scene's sun: a real `Sun` entity (ADR-0020 section 5), created after the cube
    // renderables so it carries a Light and no mesh. Loaded scenes are never given one.
    static_cast<void>(editor::create_demo_sun(*editor_scene));

    // Unique_ptrs (not plain locals) so both views can be explicitly destroyed before
    // ImGui_ImplVulkan_Shutdown() below - ~ViewportPanel() calls
    // ImGui_ImplVulkan_RemoveTexture(), which must not run after the backend has been shut
    // down. Indexed by editor::ViewMode.
    std::array<std::unique_ptr<editor::ViewportPanel>, editor::kViewCount> view_panels;
    view_panels[static_cast<std::size_t>(editor::ViewMode::Unlit)] =
        std::make_unique<editor::ViewportPanel>(*device, editor::ViewMode::Unlit);
    view_panels[static_cast<std::size_t>(editor::ViewMode::Lit)] =
        std::make_unique<editor::ViewportPanel>(*device, editor::ViewMode::Lit);
    const auto invalidate_all_picking = [&] {
        for (const auto& panel : view_panels) {
            panel->invalidate_picking();
        }
    };
    // The view that rendered last frame (nullopt: none visible) and the draw list reused
    // every frame.
    std::optional<editor::ViewMode> rendered_view;
    std::vector<scene_renderer::Draw> draw_list;
    // Play's display matrices of the moved roots, rebuilt for each rendered frame (ADR-0030).
    editor::DisplayWorld display_world;
    std::uint32_t last_skipped_draws = 0;
    // The scene's lights as the renderer consumes them, rebuilt each frame; the last ignored/
    // skipped light text that was logged (a change is logged once, not every frame).
    editor::LightFeed light_feed;
    std::string last_light_warning;
    // The scene's terrain meshes (ADR-0035, 0037:T002), rebuilt only when its geometry changes,
    // and its material (0037:T002a): the weight map and the layers' texture assets, made resident
    // through the asset manager when they change.
    editor::TerrainFeed terrain_feed(*device);
    editor::VegetationFeed vegetation_feed;
    // The character's trail through the grass on the Play clock (0038:T003b), reset outside Play.
    scene_renderer::GrassTrail grass_trail;
    const editor::TerrainTextureResolver terrain_textures =
        [&asset_manager](assets::AssetId id, assets::TextureRole role) {
            const assets::ResolveResult resolved = asset_manager.resolve_texture(id, role);
            if (!resolved.ok()) {
                AURORE_LOG_WARN("Editor", "A terrain layer texture does not resolve: {}",
                                resolved.detail);
            }
            const rhi::Texture* texture = asset_manager.find_texture(id, role);
            return texture != nullptr ? texture->bindless_index : scene_renderer::kNoTexture;
        };

    core::Camera camera{};
    camera.aspect = 16.0F / 9.0F; // recomputed from the viewport panel's own size each frame below.
    // The long view range (ADR-0036 section 5): the scene renderer draws it with reverse-Z.
    camera.near_plane = editor::kEditorNearPlane;
    camera.far_plane = editor::kEditorFarPlane;

    // Orbit-camera state (spec 0013-editor-inspector-gizmos T004b - a gap
    // found during T004 manual verification: M13's spec never addressed
    // interactive camera controls, and a fully static camera made gizmo
    // testing impractical. Human-approved 2026-09-15 scheme: right-drag
    // orbits, middle-drag pans, scroll zooms - Unity/Blender-like, no fly
    // mode). `camera.position`/`.target` are derived from this every
    // frame, below - this struct, not Camera's fields, is the source of
    // truth, avoiding drift from re-deriving spherical angles each frame.
    struct OrbitCameraState {
        core::Vec3 target{0.0F, 0.0F, 0.0F};
        float yaw = 0.0F;
        float pitch = 0.32F;
        float distance = 6.32F; // matches the prior hardcoded {0,2,6} camera position's length.
    };
    OrbitCameraState orbit_state{};
    // Zoom limits, shared by the scroll-wheel zoom and by Frame Selected so a framing result
    // never leaves the range the existing controls allow.
    constexpr float kMinOrbitDistance = editor::kOrbitMinDistance;
    constexpr float kMaxOrbitDistance = editor::kOrbitMaxDistance; // ADR-0036 section 5

    // Scene path field (T005, spec.md's "Open questions"): the project's default scene file
    // (<project>/Assets/Scenes/editor_scene.json, ADR-0019 section 1) that the File menu's
    // open/save dialogs and the path field both replace. The field is UTF-8 text; a default that
    // would not fit (never truncate inside a multi-byte sequence) falls back to the bare relative
    // file name.
    char scene_path_buffer[512];
    {
        std::string default_path = editor::scene_path_to_text(editor::default_scene_path(project));
        if (default_path.size() >= sizeof(scene_path_buffer)) {
            default_path = "editor_scene.json";
        }
        std::memcpy(scene_path_buffer, default_path.c_str(), default_path.size() + 1);
    }

    // The Scene panel's one-line result of the last import, drop or refused file operation.
    std::string import_status;
    bool import_failed = false;
    // Save, Load and Import are refused while playing (ADR-0026 section 3): nothing changes and
    // the reason shows in the Scene panel line and the log.
    const auto refused_in_play = [&](editor::PlayGuardedAction action) {
        std::optional<std::string> refusal = editor::refuse_while_playing(play_session, action);
        if (!refusal.has_value()) {
            return false;
        }
        import_status = std::move(*refusal);
        import_failed = true;
        return true;
    };

    // Operations shared by the keyboard shortcuts, the Hierarchy/Scene panel buttons and the
    // main menu bar (ADR-0019 section 4): each menu item calls exactly what the existing
    // control already runs, so they cannot diverge.
    const auto save_scene_to = [&](const std::filesystem::path& path) {
        if (refused_in_play(editor::PlayGuardedAction::SaveScene)) {
            return;
        }
        // Edited materials are written with the scene (ADR-0021 section 9); a failure keeps
        // that material dirty and is reported, and the scene is still written.
        const editor::MaterialSaveSummary saved_materials =
            editor::save_dirty_materials(asset_manager);
        if (!saved_materials.failures.empty()) {
            material_context.report(false, "Material save failed: " + saved_materials.failures[0]);
        } else if (saved_materials.saved != 0) {
            material_context.report(true, "Saved " + std::to_string(saved_materials.saved) +
                                              " material(s)");
        }
        const std::string text = editor::scene_path_to_text(path);
        if (text.size() >= sizeof(scene_path_buffer)) {
            AURORE_LOG_ERROR("Editor", "Scene save failed: path longer than {} bytes: {}",
                             sizeof(scene_path_buffer) - 1, text);
            return;
        }
        try {
            editor::ensure_default_scene_folder(project, path);
            editor_scene->save(path);
            std::memcpy(scene_path_buffer, text.c_str(), text.size() + 1);
            AURORE_LOG_INFO("Editor", "Scene saved to {}", text);
        } catch (const std::exception& ex) {
            AURORE_LOG_ERROR("Editor", "Scene save failed: {}", ex.what());
        }
    };
    // Ends the open sculpt or paint stroke (one undo entry) and logs it; while playing, the
    // terrain's collision follows the samples after a sculpt stroke (ADR-0035 section 3).
    const auto log_stroke_end = [&](const editor::TerrainStrokeEnd& end) {
        if (!end.ended) {
            return;
        }
        const bool paint = end.settings.brush == editor::SculptBrush::Paint;
        AURORE_LOG_INFO(
            "Editor", "Terrain stroke ({}{}) on entity {}:{}: {} x {} samples from ({}, {}), {}",
            editor::kSculptBrushNames[static_cast<std::size_t>(end.settings.brush)],
            paint ? " layer " + std::to_string(end.settings.layer) : std::string{},
            end.entity.index, end.entity.generation, end.rect.width, end.rect.depth, end.rect.x,
            end.rect.z, end.recorded ? "one undo entry" : "nothing recorded");
    };
    const auto rebuild_play_terrain = [&] {
        if (!play_session.playing()) {
            return;
        }
        const editor::PlayFrameResult rebuilt =
            play_session.rebuild_terrain(editor_scene, selection);
        if (!rebuilt.error.empty()) {
            invalidate_all_picking();
            import_status = rebuilt.error;
            import_failed = true;
        } else {
            AURORE_LOG_INFO("Editor", "Play terrain collision rebuilt from its samples");
        }
    };
    const auto log_plant_stroke_end = [&](const editor::PlantStrokeEnd& end) {
        if (end.ended) {
            AURORE_LOG_INFO("Editor", "Plant stroke: {} added, {} removed, {}", end.added,
                            end.removed, end.recorded ? "one undo entry" : "nothing recorded");
        }
    };
    // A sculpt stroke moves the surface: the plants follow on the stroke's own entry (0038:T004).
    const auto resnap_after = [&](std::uint64_t pushes_before) {
        const std::size_t moved =
            editor::resnap_plants(editor_scene->registry(), active_history(), pushes_before);
        if (moved > 0) {
            AURORE_LOG_INFO("Editor", "Re-snapped {} plants to the terrain", moved);
        }
    };
    const auto finish_stroke = [&] {
        const std::uint64_t pushes = active_history().pushes();
        const editor::TerrainStrokeEnd end = editor::finish_terrain_stroke(terrain_tool);
        log_stroke_end(end);
        if (end.heights_changed()) {
            resnap_after(pushes);
            rebuild_play_terrain();
        }
        log_plant_stroke_end(editor::finish_plant_stroke(plant_tool));
    };
    const auto load_scene_from = [&](const std::filesystem::path& path) {
        if (refused_in_play(editor::PlayGuardedAction::LoadScene)) {
            return;
        }
        finish_stroke();
        const std::string text = editor::scene_path_to_text(path);
        if (text.size() >= sizeof(scene_path_buffer)) {
            AURORE_LOG_ERROR("Editor", "Scene load failed: path longer than {} bytes: {}",
                             sizeof(scene_path_buffer) - 1, text);
            return;
        }
        // Scene::load() emplaces newly-created entities into the existing Registry rather
        // than replacing it (M11) - a fresh Scene is constructed and loaded into instead
        // (mirrors samples/scene_demo's Key::K handling exactly). MeshRenderer and MaterialRef
        // round-trip through Scene serialization; DemoColor remains session-local - re-attach
        // so the reloaded hierarchy remains visible. Scene::load()
        // already logs via AURORE_LOG_FATAL on failure (M11) and throws - caught here so a
        // missing/malformed file logs and leaves the editor running rather than crashing it
        // (spec 0012 R4).
        try {
            editor::load_scene_preserving_selection(
                editor_scene, selection, edit_history, path, [&](scene::Scene& reloaded) {
                    // A scene load never fails for unresolved meshes: they are logged once per
                    // id, keep their entities and references, and are counted in the Scene panel.
                    static_cast<void>(
                        editor::prepare_editor_scene(reloaded.registry(), asset_manager));
                });
            environment_state.scene_replaced();
            reset_fog_history = true;
            std::memcpy(scene_path_buffer, text.c_str(), text.size() + 1);
            AURORE_LOG_INFO("Editor", "Scene reloaded from {}", text);
        } catch (const std::exception& ex) {
            AURORE_LOG_ERROR("Editor", "Scene load failed: {}", ex.what());
        }
    };
    // While playing, an undone or redone stroke reaches the collision too (it may be any entry, so
    // the rebuild is unconditional; nothing is built without a terrain).
    const auto undo_action = [&] {
        finish_stroke();
        if (!active_history().undo(*editor_scene, selection)) {
            AURORE_LOG_INFO("Editor", "Undo: nothing to undo");
        } else {
            rebuild_play_terrain();
        }
    };
    const auto redo_action = [&] {
        finish_stroke();
        if (!active_history().redo(*editor_scene, selection)) {
            AURORE_LOG_INFO("Editor", "Redo: nothing to redo");
        } else {
            rebuild_play_terrain();
        }
    };
    const auto duplicate_action = [&] {
        const ecs::Entity source = selection.selected(editor_scene->registry());
        const ecs::Entity copy = active_history().duplicate(*editor_scene, selection, source);
        if (copy != ecs::kNullEntity) {
            AURORE_LOG_INFO("Editor", "Duplicated entity {}:{} as {}:{}", source.index,
                            source.generation, copy.index, copy.generation);
        } else {
            AURORE_LOG_INFO("Editor", "Duplicate: nothing to duplicate (no valid selection)");
        }
    };
    // Create menu / Hierarchy buttons: one undoable entry, a child of the selection or a root,
    // selected on creation.
    const auto create_empty_action = [&] {
        static_cast<void>(active_history().create(*editor_scene, selection,
                                                  selection.selected(editor_scene->registry())));
    };
    const auto create_light_action = [&](ecs::LightType type) {
        static_cast<void>(active_history().create_light(
            *editor_scene, selection, selection.selected(editor_scene->registry()), type));
    };
    // Create > Terrain (0037:T003): a root entity with a generated terrain, one undoable entry;
    // refused in Play (ADR-0035 section 5) and while the scene has a terrain (one per scene).
    const auto create_terrain_action = [&] {
        if (refused_in_play(editor::PlayGuardedAction::EditTerrainData)) {
            return;
        }
        const std::uint64_t pushes = active_history().pushes();
        const ecs::Entity created =
            editor::create_terrain_entity(*editor_scene, active_history(), selection);
        if (created == ecs::kNullEntity) {
            AURORE_LOG_WARN("Editor", "Create Terrain refused: the scene already has a terrain "
                                      "(one terrain per scene)");
        } else {
            AURORE_LOG_INFO("Editor", "Created terrain entity {}:{} ({} x {} samples)",
                            created.index, created.generation,
                            editor_scene->registry().get<ecs::Terrain>(created).sample_count,
                            editor_scene->registry().get<ecs::Terrain>(created).sample_count);
            resnap_after(pushes);
        }
    };
    // Create > Vegetation (0038:T004): a root entity with an empty vegetation, one undoable entry;
    // refused in Play and while the scene has a vegetation (one per scene, ADR-0037 section 7).
    const auto create_vegetation_action = [&] {
        if (refused_in_play(editor::PlayGuardedAction::EditVegetationData)) {
            return;
        }
        const ecs::Entity created =
            editor::create_vegetation_entity(*editor_scene, active_history(), selection);
        if (created == ecs::kNullEntity) {
            AURORE_LOG_WARN("Editor", "Create Vegetation refused: the scene already has a "
                                      "vegetation (one vegetation per scene)");
        } else {
            AURORE_LOG_INFO("Editor", "Created vegetation entity {}:{}", created.index,
                            created.generation);
        }
    };
    // The orbit state changes here; the matrices of an already-built frame are unchanged, so
    // the result shows on the next frame.
    const auto frame_action = [&] {
        const ecs::Entity framed = selection.selected(editor_scene->registry());
        const editor::FrameCamera frame_camera{.vertical_fov_radians = camera.fov_radians,
                                               .aspect = camera.aspect,
                                               .min_distance = kMinOrbitDistance,
                                               .max_distance = kMaxOrbitDistance};
        const auto fit =
            editor::frame_entity(editor_scene->registry(), asset_manager, framed, frame_camera);
        if (fit.has_value()) {
            orbit_state.target = fit->target;
            orbit_state.distance = fit->distance;
            AURORE_LOG_INFO("Editor",
                            "Frame selected entity {}:{}: target ({:.3f}, {:.3f}, {:.3f}), "
                            "distance {:.3f}",
                            framed.index, framed.generation, fit->target.x, fit->target.y,
                            fit->target.z, fit->distance);
        } else {
            AURORE_LOG_INFO("Editor", "Frame selected: nothing to frame (no valid selection)");
        }
    };

    // Scene files are chosen through the OS dialogs (ADR-0019 section 4); the path field keeps
    // working. A dialog opens in the folder of the current scene path; when that is the project's
    // default scene folder it is created first (a fresh project has none, and the dialog would
    // otherwise fall back to an unrelated folder).
    const std::array<platform::FileFilter, 2> scene_file_filters = {
        platform::FileFilter{.name = "Scene files", .pattern = "*.json"},
        platform::FileFilter{.name = "All files", .pattern = "*.*"}};
    const auto current_scene_path = [&] { return editor::scene_path_from_text(scene_path_buffer); };
    const auto scene_dialog_folder = [&] {
        const std::filesystem::path scene = current_scene_path();
        try {
            editor::ensure_default_scene_folder(project, scene);
        } catch (const std::exception& ex) {
            AURORE_LOG_WARN("Editor", "Cannot create the default scene folder: {}", ex.what());
        }
        return scene.parent_path();
    };
    // File > Import Mesh... (ADR-0019 section 5): the OS dialog starts in the project's Assets
    // folder; the one-line result (success or the cause of a refusal) shows in the Scene panel.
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
    // asset; the Scene window's combo and the Assets window list it on the next frame.
    const std::array<platform::FileFilter, 2> environment_file_filters = {
        platform::FileFilter{.name = "Radiance HDR images", .pattern = "*.hdr"},
        platform::FileFilter{.name = "All files", .pattern = "*.*"}};
    const auto import_environment_from = [&](const std::filesystem::path& path) {
        if (refused_in_play(editor::PlayGuardedAction::ImportEnvironment)) {
            return;
        }
        const editor::EnvironmentImportResult imported =
            editor::import_environment(asset_manager, path);
        import_status = imported.message;
        import_failed = !imported.ok;
    };
    const auto import_mesh_from = [&](const std::filesystem::path& path) {
        if (refused_in_play(editor::PlayGuardedAction::ImportMesh)) {
            return;
        }
        const editor::ImportResult imported =
            editor::import_model(asset_manager, *editor_scene, selection, active_history(), path);
        import_status = imported.message;
        import_failed = !imported.ok;
    };
    // A mesh released over a view image is placed where the drop rule says; a material is assigned
    // to the entity under the drop texel (ADR-0022 sections 5 and 6). Every failure changes
    // nothing and says why once (the log and the Scene panel line; a material also the
    // Inspector's Material line).
    const auto handle_asset_drop = [&](editor::ViewportPanel& panel,
                                       const editor::AssetDropRequest& drop) {
        if (drop.kind == assets::AssetKind::Mesh) {
            const std::optional<editor::DropPoint> point = panel.drop_point_at(drop.cursor);
            editor::ImportResult placed;
            if (point.has_value()) {
                placed = editor::place_cataloged_mesh(asset_manager, *editor_scene, selection,
                                                      active_history(), drop.id, point->position);
            } else {
                placed.message = "Not placed: the view under the cursor is not available";
                AURORE_LOG_ERROR("Editor", "{}", placed.message);
            }
            import_status = placed.message;
            import_failed = !placed.ok;
        } else if (drop.kind == assets::AssetKind::Material) {
            // The pick's own texel mapping and readback rules (a stale frame or scene epoch is
            // unavailable).
            const std::optional<editor::ViewportTexel> texel =
                editor::viewport_texel_at(panel.image_region(), drop.cursor);
            editor::AuthoringResult assigned;
            if (texel.has_value()) {
                assigned = editor::drop_material(
                    asset_manager, editor_scene->registry(), active_history(), selection, *texel,
                    drop.id, [&](std::uint32_t x, std::uint32_t y, std::uint64_t scene_epoch) {
                        return panel.read_pixel(x, y, scene_epoch);
                    });
            } else {
                assigned = editor::assign_dropped_material(asset_manager, editor_scene->registry(),
                                                           active_history(), std::nullopt, drop.id);
            }
            material_context.report(assigned.ok, assigned.message);
            // The Inspector shows its line only for an entity with a mesh; the Scene panel
            // line is always visible.
            import_status = assigned.message;
            import_failed = !assigned.ok;
        } else if (drop.kind == assets::AssetKind::Environment) {
            // The scene environment (ADR-0023 sections 2 and 6): one undo step; the asset must be
            // an environment of the project. The GPU build follows on the next frame.
            const editor::AuthoringResult set = editor::drop_environment(
                asset_manager.catalog(), *editor_scene, active_history(), drop.id);
            import_status = set.message;
            import_failed = !set.ok;
            if (set.ok) {
                AURORE_LOG_INFO("Editor", "{}", set.message);
            } else {
                AURORE_LOG_WARN("Editor", "{}", set.message);
            }
        }
    };
    // Play mode controls (ADR-0026 sections 4, 5 and 7): the Play menu, the bar's controls, Ctrl+P
    // and Escape. Each scene swap invalidates picking (the selection epoch changes too); a
    // refusal or failure shows in the Scene panel line (and the log, PlaySession).
    const auto report_play_error = [&](const std::string& message) {
        import_status = message;
        import_failed = true;
    };
    const auto play_action = [&] {
        finish_stroke();
        if (play_session.paused()) {
            play_session.resume();
            return;
        }
        // The editor view's horizontal facing now: the follow camera's starting yaw (ADR-0029
        // section 2), or without one the yaw `move` is relative to for the session (ADR-0028
        // section 6). The editor view itself is not moved by Play.
        const editor::PlayStartResult started = play_session.play(
            editor_scene, selection,
            [&](scene::Scene& runtime) {
                static_cast<void>(editor::prepare_editor_scene(runtime.registry(), asset_manager));
            },
            editor::reference_yaw_from_view(camera.target - camera.position));
        if (started.status == editor::PlayStartStatus::Started) {
            reset_fog_history = true;
            play_clock_origin = editor_seconds();
            invalidate_all_picking();
            input_panel_model.clear();
            import_status = "Playing: " + std::to_string(started.bodies) + " physics bodies";
            import_failed = false;
        } else {
            report_play_error(started.message);
        }
    };
    const auto stop_action = [&] {
        finish_stroke();
        if (play_session.stop(editor_scene, selection)) {
            reset_fog_history = true;
            invalidate_all_picking();
            import_status = "Stopped: the scene is back as it was before Play";
            import_failed = false;
        }
    };
    const auto step_action = [&] {
        const editor::PlayFrameResult stepped = play_session.step_once(editor_scene, selection);
        if (!stepped.error.empty()) {
            invalidate_all_picking();
            report_play_error(stepped.error);
        }
    };

    // The dockable Assets window and its View > Assets toggle (0023:T001).
    editor::AssetBrowserPanel asset_browser_panel;
    bool assets_panel_open = true;
    // Session-only (never serialized): outlines of every collider, not only the selected one.
    bool show_all_colliders = false;
    // The thumbnails and the preview pane of the Assets window (0023:T003): a second,
    // preview-only scene renderer plus pooled images, shading with the editor's default material.
    std::unique_ptr<editor::AssetPreview> asset_preview;
    try {
        asset_preview =
            std::make_unique<editor::AssetPreview>(*device, asset_manager, draw_material);
    } catch (const std::exception& ex) {
        AURORE_LOG_ERROR("Editor", "Cannot create the asset previews: {}", ex.what());
        return 1;
    }
    const editor::MenuOperations menu_ops{
        .choose_mesh_to_import = [&]() -> std::optional<std::filesystem::path> {
            if (refused_in_play(editor::PlayGuardedAction::ImportMesh)) {
                return std::nullopt;
            }
            return platform::open_file_dialog(app.window(), "Import Mesh", mesh_file_filters,
                                              project.assets_dir());
        },
        .import_mesh = import_mesh_from,
        .choose_environment_to_import = [&]() -> std::optional<std::filesystem::path> {
            if (refused_in_play(editor::PlayGuardedAction::ImportEnvironment)) {
                return std::nullopt;
            }
            return platform::open_file_dialog(app.window(), "Import Environment",
                                              environment_file_filters, project.assets_dir());
        },
        .import_environment = import_environment_from,
        .choose_scene_to_open = [&]() -> std::optional<std::filesystem::path> {
            if (refused_in_play(editor::PlayGuardedAction::LoadScene)) {
                return std::nullopt;
            }
            return platform::open_file_dialog(app.window(), "Load Scene", scene_file_filters,
                                              scene_dialog_folder());
        },
        .choose_scene_to_save = [&]() -> std::optional<std::filesystem::path> {
            if (refused_in_play(editor::PlayGuardedAction::SaveScene)) {
                return std::nullopt;
            }
            return platform::save_file_dialog(
                app.window(), "Save Scene As", scene_file_filters, scene_dialog_folder(),
                editor::scene_path_to_text(current_scene_path().filename()));
        },
        .current_scene_path = current_scene_path,
        .load_scene = load_scene_from,
        .save_scene = save_scene_to,
        .quit =
            [&] {
                AURORE_LOG_INFO("Editor", "Quit chosen from the menu, closing.");
                app.window().request_close();
            },
        .undo = undo_action,
        .redo = redo_action,
        .duplicate = duplicate_action,
        .frame_selected = frame_action,
        .create_empty_entity = create_empty_action,
        .create_directional_light = [&] { create_light_action(ecs::LightType::Directional); },
        .create_point_light = [&] { create_light_action(ecs::LightType::Point); },
        .create_terrain = create_terrain_action,
        .create_vegetation = create_vegetation_action,
        .toggle_assets_panel = [&] { assets_panel_open = !assets_panel_open; },
        .toggle_show_all_colliders = [&] { show_all_colliders = !show_all_colliders; },
        .play = play_action,
        .pause = [&] { play_session.pause(); },
        .step = step_action,
        .stop = stop_action,
    };
    const auto current_menu_state = [&] {
        return editor::MenuState{.can_undo = active_history().can_undo(),
                                 .can_redo = active_history().can_redo(),
                                 .has_selection = selection.selected(editor_scene->registry()) !=
                                                  ecs::kNullEntity,
                                 .assets_panel_open = assets_panel_open,
                                 .show_all_colliders = show_all_colliders,
                                 .gizmo_active = ImGuizmo::IsUsing(),
                                 .playing = play_session.playing(),
                                 .paused = play_session.paused()};
    };

    int last_width = app.window().width();
    int last_height = app.window().height();
    float last_mouse_x = app.input().state().mouse_x();
    float last_mouse_y = app.input().state().mouse_y();

    app.run([&](float delta_seconds) {
        // delta_seconds steps the Play simulation only (the session's backend owns the fixed step).
        const auto& input = app.input().state();
        // Ctrl+P while the mouse is captured: ImGui gets no keys then, so it is read here from the
        // platform keys (ADR-0027 section 6); it stops Play like the shortcut, which releases.
        if (play_capture.captured() && editor::captured_ctrl_p(input)) {
            const editor::MenuState play_state = current_menu_state();
            static_cast<void>(editor::execute_menu_command(editor::play_toggle_command(play_state),
                                                           play_state, menu_ops));
        }
        // The capture's releases (ADR-0027 section 3), before Escape's own meaning: Escape while
        // captured only releases; Pause, Stop, focus loss, minimizing and the window's own
        // release always release.
        const bool escape_pressed = input.was_pressed(Key::Escape) &&
                                    !ImGui::GetIO().WantTextInput &&
                                    !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId |
                                                                     ImGuiPopupFlags_AnyPopupLevel);
        const editor::CaptureFrame capture_frame{.playing = play_session.playing(),
                                                 .paused = play_session.paused(),
                                                 .focused = app.window().has_focus(),
                                                 .minimized = app.window().width() <= 0 ||
                                                              app.window().height() <= 0,
                                                 .escape_pressed = escape_pressed,
                                                 .window_captured = app.window().cursor_captured()};
        const editor::CaptureUpdate capture_update = play_capture.begin_frame(capture_frame);
        if (capture_update.release != editor::CaptureRelease::None) {
            release_capture(capture_update.release);
        }
        // WantTextInput is last frame's ImGui state: Escape belongs to an active text
        // field (it cancels the edit) and must not close the editor (ADR-0018 section 1).
        // A menu or popup that is open owns Escape too (it closes it, it must not close the
        // editor).
        // While playing, Escape stops Play instead (ADR-0026 section 5); it is refused like the
        // Stop command while a gizmo drag owns the input.
        // Escape that released the capture does nothing else (ADR-0027 section 3).
        if (escape_pressed && !capture_update.escape_consumed) {
            const editor::MenuState escape_state = current_menu_state();
            if (editor::escape_command(escape_state) == editor::MenuCommand::Stop) {
                if (editor::command_enabled(editor::MenuCommand::Stop, escape_state)) {
                    AURORE_LOG_INFO("Editor", "Escape pressed, stopping Play.");
                    stop_action();
                }
            } else {
                AURORE_LOG_INFO("Editor", "Escape pressed, closing.");
                app.window().request_close();
                return;
            }
        }

        const int cur_width = app.window().width();
        const int cur_height = app.window().height();
        if (cur_width <= 0 || cur_height <= 0) {
            // Minimized: a zero-extent swapchain is invalid (KI-0015), so neither resize nor
            // render. last_width/last_height keep the last real size, so restoring resizes
            // only if the size actually changed. Picking is unavailable until a matching
            // submitted frame exists again.
            invalidate_all_picking();
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            return;
        }
        if (cur_width != last_width || cur_height != last_height) {
            last_width = cur_width;
            last_height = cur_height;
            invalidate_all_picking();
            device->resize_swapchain(cur_width, cur_height);
        }

        // Play: one frame of simulation (not while minimized, above, or paused). A backend
        // failure has already stopped Play and restored the authored scene. The actions come from
        // the routed devices (ADR-0027 section 6): keyboard and mouse only while captured, the
        // gamepad while running unless a text field has the keyboard (last frame's ImGui state).
        if (play_session.playing()) {
            const editor::ActionRouting routing =
                editor::route_actions(play_capture.captured(), play_session.playing(),
                                      play_session.paused(), ImGui::GetIO().WantTextInput);
            const editor::FrameActions frame_actions =
                editor::resolve_frame_actions(input, routing, delta_seconds);
            input_panel_model.add_frame(frame_actions);
            const editor::PlayFrameResult played = play_session.advance(
                editor_scene, selection, delta_seconds, frame_actions.combined);
            if (!played.error.empty()) {
                invalidate_all_picking();
                report_play_error(played.error);
            }
        }

        scene::propagate_world_transforms(editor_scene->registry());
        // The scene's lights for this frame: the panel's count lines and the renderer both use
        // them (the renderer's ignored counts are those of the last rendered frame).
        editor::collect_light_feed(editor_scene->registry(), light_feed);
        terrain_feed.update(editor_scene->registry(), terrain_textures);
        const auto make_light_summary = [&] {
            const scene_renderer::FrameStats& stats = renderer->frame_stats();
            return editor::LightSummary{.directional = light_feed.directional,
                                        .point = light_feed.point,
                                        .ignored_directional = stats.ignored_directional,
                                        .ignored_point = stats.ignored_point,
                                        .unusable = light_feed.unusable};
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
        const float mouse_dx = mouse_x - last_mouse_x;
        const float mouse_dy = mouse_y - last_mouse_y;
        last_mouse_x = mouse_x;
        last_mouse_y = mouse_y;

        // Suspended while the mouse is captured (ADR-0027 section 6): the hover flag is a frame
        // old.
        if (!play_capture.captured() && std::ranges::any_of(view_panels, [](const auto& panel) {
                return panel->is_hovered();
            })) {
            constexpr float kOrbitSpeed = 0.005F;
            constexpr float kPanSpeed = 0.0015F;
            constexpr float kMinPitch = -1.5F;
            constexpr float kMaxPitch = 1.5F;

            if (input.is_mouse_down(platform::MouseButton::Right)) {
                // Inverted (matches Blender/Maya-style "grab the world"
                // orbit, human feedback 2026-09-15): dragging up orbits
                // the camera down (not up), dragging left orbits it
                // right (not left).
                orbit_state.yaw += mouse_dx * kOrbitSpeed;
                orbit_state.pitch =
                    std::clamp(orbit_state.pitch + mouse_dy * kOrbitSpeed, kMinPitch, kMaxPitch);
            }
            if (input.is_mouse_down(platform::MouseButton::Middle)) {
                const core::Vec3 forward = glm::normalize(orbit_state.target - camera.position);
                const core::Vec3 right =
                    glm::normalize(glm::cross(forward, core::Vec3{0.0F, 1.0F, 0.0F}));
                const core::Vec3 cam_up = glm::cross(right, forward);
                orbit_state.target +=
                    (-right * mouse_dx + cam_up * mouse_dy) * kPanSpeed * orbit_state.distance;
            }
            orbit_state.distance =
                editor::orbit_zoom(orbit_state.distance, input.mouse_scroll_delta());
        }

        camera.target = orbit_state.target;
        camera.position = orbit_state.target +
                          orbit_state.distance *
                              core::Vec3{std::cos(orbit_state.pitch) * std::sin(orbit_state.yaw),
                                         std::sin(orbit_state.pitch),
                                         std::cos(orbit_state.pitch) * std::cos(orbit_state.yaw)};

        // Computed before the panel draws below (using last frame's
        // viewport size - a one-frame-latency read on resize, matching the identical,
        // already-accepted precedent) so the gizmo (drawn inside draw_panel(), which
        // must run while the view's window is still current) has a
        // view/projection to manipulate against. The size is the view that rendered last.
        const editor::ViewportPanel& aspect_panel =
            *view_panels[static_cast<std::size_t>(rendered_view.value_or(editor::ViewMode::Unlit))];
        if (aspect_panel.height() > 0) {
            camera.aspect = static_cast<float>(aspect_panel.width()) /
                            static_cast<float>(aspect_panel.height());
        }
        // While Play runs (paused or not) with a character and an eligible camera, the views
        // render, pick and place gizmos through the follow camera (ADR-0029 section 4), at its
        // display pose (ADR-0030 section 5): blended between its last two tick states while
        // running, the exact tick state while paused or after a Step, so a paused pick or gizmo
        // matches what is drawn. Play never reads or writes the orbit state above, so Stop shows
        // the editor view unchanged. The drop fallback distance follows the camera that renders
        // (the follow camera's boom).
        const std::optional<core::Camera> follow_camera =
            play_session.display_follow_camera(camera.aspect);
        const core::Camera view_camera = follow_camera.value_or(camera);
        const float view_distance =
            follow_camera.has_value() && play_session.camera_system() != nullptr
                ? std::max(play_session.camera_system()->boom(), kMinOrbitDistance)
                : orbit_state.distance;
        const core::Mat4 camera_view = view_camera.view();
        const core::Mat4 camera_projection =
            core::perspective(view_camera.fov_radians, view_camera.aspect, view_camera.near_plane,
                              view_camera.far_plane);

        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ImGuizmo::BeginFrame();
        // Before the dockspace, so the fresh dock layout's work area already excludes the bar.
        const std::optional<editor::MenuCommand> menu_command =
            editor::draw_main_menu_bar(current_menu_state());

        const ImGuiID dockspace_id =
            ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode);
        if (apply_initial_layout && editor::apply_fresh_dock_layout(dockspace_id)) {
            apply_initial_layout = false;
        }
        // The terrain tool (0037:T003a) is on while its switch is, the selection is the drawn
        // terrain and Play is not running (a click then captures the mouse, ADR-0027 section 3).
        const std::optional<ecs::Entity> drawn_terrain =
            scene::colliding_terrain(editor_scene->registry());
        // The plant brush (0038:T004) is on while its switch is, the selection is the scene's
        // vegetation, a terrain is drawn and Play is off (vegetation data is not edited in Play).
        // It takes the views' pointer before the terrain tool when one entity has both.
        const scene::VegetationChoice vegetation_choice =
            scene::choose_vegetation(editor_scene->registry());
        const bool plant_tool_on =
            plant_tool.active && drawn_terrain.has_value() && vegetation_choice.found &&
            selection.selected(editor_scene->registry()) == vegetation_choice.entity &&
            !play_session.playing() && !play_capture.captured();
        const bool terrain_tool_on =
            !plant_tool_on && terrain_tool.active && drawn_terrain.has_value() &&
            selection.selected(editor_scene->registry()) == *drawn_terrain &&
            !(play_session.playing() && !play_session.paused()) && !play_capture.captured();
        if (!terrain_tool_on && !plant_tool_on) {
            terrain_brush_ring.clear();
        }
        std::optional<editor::TerrainToolPointer> terrain_pointer;
        // Both views draw their window (a hidden tab draws nothing); the gizmo and the pick
        // admission follow the visible one(s).
        for (const auto& panel : view_panels) {
            // The gizmo manipulates against this window's own aspect, not another view's.
            core::Camera panel_camera = view_camera;
            if (panel->height() > 0) {
                panel_camera.aspect =
                    static_cast<float>(panel->width()) / static_cast<float>(panel->height());
            }
            panel->draw_panel(
                *editor_scene, selection.selected(editor_scene->registry()), camera_view,
                core::perspective(panel_camera.fov_radians, panel_camera.aspect,
                                  panel_camera.near_plane, panel_camera.far_plane),
                active_history(), show_all_colliders, editor::editor_mode(current_menu_state()),
                editor::TerrainToolView{.active = terrain_tool_on || plant_tool_on,
                                        .brush_ring = terrain_brush_ring});
            if (auto pointer = panel->take_terrain_pointer(); pointer && !terrain_pointer) {
                terrain_pointer = pointer;
            }
            // Applied before Hierarchy/Inspector and this frame's render so both show
            // the pick immediately; the gizmo target converges by the next UI frame.
            const std::optional<editor::ViewportTexel> texel = panel->take_pick_request();
            // While Play runs, a click in a view captures the mouse instead of picking
            // (ADR-0027 section 3); paused, it picks as before.
            if (texel.has_value() && play_session.playing() && !play_session.paused()) {
                if (play_capture.click_in_view(capture_frame)) {
                    const editor::ViewportImageRegion& image = panel->image_region();
                    app.window().capture_cursor(static_cast<int>(image.min.x),
                                                static_cast<int>(image.min.y),
                                                static_cast<int>(image.max.x - image.min.x),
                                                static_cast<int>(image.max.y - image.min.y));
                    if (app.window().cursor_captured()) {
                        block_imgui_input(true);
                        AURORE_LOG_INFO("Editor", "Mouse captured in {} (Escape releases)",
                                        panel->title());
                    } else {
                        play_capture.capture_failed();
                        AURORE_LOG_WARN("Editor", "Mouse capture refused by the window");
                    }
                }
            } else if (texel.has_value()) {
                const bool applied = editor::apply_viewport_pick(
                    selection, editor_scene->registry(), *texel,
                    [&](std::uint32_t x, std::uint32_t y, std::uint64_t scene_epoch) {
                        return panel->read_pixel(x, y, scene_epoch);
                    });
                const ecs::Entity picked = selection.selected(editor_scene->registry());
                const auto& image = panel->image_region();
                const std::string selected_text =
                    picked == ecs::kNullEntity
                        ? "none"
                        : std::to_string(picked.index) + ":" + std::to_string(picked.generation);
                AURORE_LOG_INFO("Editor",
                                "{} pick texel ({}, {}) of {}x{} at image origin ({}, {}): {}; "
                                "selected entity {}",
                                panel->title(), texel->x, texel->y, image.width, image.height,
                                image.min.x, image.min.y,
                                applied ? "applied" : "unavailable/stale, selection preserved",
                                selected_text);
            }
        }
        // One frame of the tool: a stroke dabs while the button is held and ends on release (one
        // undo entry, and while Play is paused the collision is rebuilt); the brush outline follows
        // the cursor's hit.
        {
            const std::uint64_t pushes = active_history().pushes();
            const editor::TerrainToolFrame tool_frame = editor::update_terrain_tool(
                terrain_tool, *editor_scene, active_history(),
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
                plant_tool, *editor_scene, active_history(),
                plant_tool_on && terrain_pointer ? terrain_pointer->ray : std::nullopt,
                plant_tool_on && terrain_pointer && terrain_pointer->pressed,
                plant_tool_on && terrain_pointer && terrain_pointer->down);
            log_plant_stroke_end(plant_frame.end);
            terrain_brush_ring.clear();
            const bool terrain_drawn = drawn_terrain &&
                                       editor_scene->registry().valid(*drawn_terrain) &&
                                       editor_scene->registry().has<ecs::Terrain>(*drawn_terrain);
            if (terrain_drawn) {
                const ecs::Terrain& terrain =
                    editor_scene->registry().get<ecs::Terrain>(*drawn_terrain);
                const core::Vec3 translation =
                    editor_scene->registry().get<ecs::Transform>(*drawn_terrain).position;
                if (terrain_tool_on && tool_frame.hover) {
                    terrain_brush_ring =
                        editor::terrain_brush_ring(terrain, translation, tool_frame.hover->local,
                                                   terrain_tool.settings.radius);
                } else if (plant_tool_on && plant_frame.hover) {
                    terrain_brush_ring = editor::terrain_brush_ring(
                        terrain, translation,
                        editor::TerrainPoint{.x = plant_frame.hover->x - translation.x,
                                             .z = plant_frame.hover->z - translation.z},
                        plant_tool.settings.radius);
                }
            }
        }
        // At most one view renders per frame (the renderer's frame state is single).
        std::array<editor::ViewState, editor::kViewCount> view_states{};
        for (std::size_t i = 0; i < editor::kViewCount; ++i) {
            view_states[i] = {.visible = view_panels[i]->is_visible(),
                              .hovered = view_panels[i]->is_hovered()};
        }
        rendered_view = editor::choose_rendered_view(view_states, rendered_view);
        const editor::HierarchyActions hierarchy_actions =
            editor::draw_hierarchy_panel(*editor_scene, selection, active_history());
        material_context.edit_refusal =
            editor::play_refusal(play_session, editor::PlayGuardedAction::EditMaterialAsset);
        material_context.terrain_refusal =
            editor::play_refusal(play_session, editor::PlayGuardedAction::EditTerrainData);
        material_context.vegetation_refusal =
            editor::play_refusal(play_session, editor::PlayGuardedAction::EditVegetationData);
        editor::draw_inspector_panel(*editor_scene, selection.selected(editor_scene->registry()),
                                     selection.scene_epoch(), active_history(), material_context);
        asset_preview->begin_frame(asset_manager.catalog());
        asset_browser_panel.draw(asset_manager, *asset_preview, assets_panel_open);
        // A browser asset released over a view image (0023:T004), handled after the panels like
        // the menu commands so a scene change never lands between two panels of one frame.
        for (const auto& panel : view_panels) {
            if (const auto drop = panel->take_drop_request()) {
                handle_asset_drop(*panel, *drop);
            }
        }

        // The Input panel, shown while playing (ADR-0027 section 7).
        if (play_session.playing()) {
            editor::draw_input_panel(
                editor::InputPanelView{.model = &input_panel_model,
                                       .last_tick = play_session.last_tick_actions(),
                                       .captured = play_capture.captured(),
                                       .paused = play_session.paused(),
                                       .gamepad_connected = input.gamepad_connected()});
        }

        const editor::LightSummary light_summary = make_light_summary();
        const std::string light_status = editor::light_count_text(light_summary);
        const std::string light_warning = editor::light_warning_text(light_summary);
        const editor::SceneIoAction io_action = editor::draw_scene_io_panel(
            scene_path_buffer, sizeof(scene_path_buffer),
            editor::count_unresolved_meshes(editor_scene->registry(), asset_manager),
            asset_manager.dirty_materials().size(), light_status, light_warning, import_status,
            import_failed);
        // The scene's environment (ADR-0023 section 6): reconcile the GPU build with the scene's
        // value (assignment, load, undo/redo), then draw the Scene panel's section.
        environment_state.sync(*editor_scene);
        editor::draw_environment_section(*editor_scene, active_history(), asset_manager.catalog(),
                                         environment_state.status());
        // The scene's exposure and computed sky (ADR-0033 section 6).
        editor::draw_sky_section(*editor_scene, active_history());
        editor::draw_fog_section(*editor_scene, active_history());
        // The OS dialog of a material texture slot runs here, after the panels, like the menu
        // commands (the Inspector only records the request).
        if (material_context.texture_pick.has_value()) {
            const editor::TexturePickRequest request = *material_context.texture_pick;
            material_context.texture_pick.reset();
            if (std::optional<std::string> refusal = editor::refuse_while_playing(
                    play_session, editor::PlayGuardedAction::EditMaterialAsset)) {
                material_context.report(false, std::move(*refusal));
            } else if (const std::optional<std::filesystem::path> chosen =
                           platform::open_file_dialog(app.window(), "Choose Texture",
                                                      texture_file_filters, project.assets_dir())) {
                const editor::AuthoringResult result = editor::set_material_texture_from_file(
                    asset_manager, active_history(), request.material, request.slot, *chosen);
                material_context.report(result.ok, result.message);
            }
        }
        // The Terrain entry's file requests (0037:T003) run here too: a height map to import or a
        // layer map's texture (imported into the project like a material slot's).
        if (material_context.terrain_pick.has_value()) {
            const editor::TerrainPickRequest request = *material_context.terrain_pick;
            material_context.terrain_pick.reset();
            std::optional<editor::TerrainAuthoringResult> result;
            if (std::optional<std::string> refusal = editor::refuse_while_playing(
                    play_session, editor::PlayGuardedAction::EditTerrainData)) {
                result =
                    editor::TerrainAuthoringResult{.ok = false, .message = std::move(*refusal)};
            } else if (request.height_map) {
                if (const std::optional<std::filesystem::path> chosen =
                        platform::open_file_dialog(app.window(), "Import Height Map",
                                                   height_map_file_filters, project.assets_dir())) {
                    const std::uint64_t pushes = active_history().pushes();
                    result = editor::import_terrain_file(editor_scene->registry(), active_history(),
                                                         request.entity, *chosen);
                    if (result->ok) {
                        resnap_after(pushes);
                    }
                }
            } else if (const std::optional<std::filesystem::path> chosen =
                           platform::open_file_dialog(app.window(), "Choose Terrain Texture",
                                                      texture_file_filters, project.assets_dir())) {
                const editor::TextureImport imported =
                    editor::import_texture_file(asset_manager, *chosen);
                result =
                    imported.error.empty()
                        ? editor::set_terrain_layer_texture(editor_scene->registry(),
                                                            active_history(), request.entity,
                                                            request.layer, request.map, imported.id)
                        : editor::TerrainAuthoringResult{.ok = false, .message = imported.error};
            }
            if (result.has_value()) {
                if (result->ok) {
                    AURORE_LOG_INFO("Editor", "Terrain: {}", result->message);
                } else {
                    AURORE_LOG_WARN("Editor", "Terrain: {}", result->message);
                }
                material_context.report_terrain(result->ok, result->message);
            }
        }
        if (io_action.save_clicked) {
            save_scene_to(editor::scene_path_from_text(scene_path_buffer));
        }
        if (io_action.load_clicked) {
            load_scene_from(editor::scene_path_from_text(scene_path_buffer));
        }
        // The menu item chosen this frame runs after the panels, like the Scene panel buttons,
        // so a scene replacement never lands between two panels of one frame. Re-evaluated
        // against the current state: a panel above may have changed history or selection.
        if (menu_command.has_value()) {
            static_cast<void>(
                editor::execute_menu_command(*menu_command, current_menu_state(), menu_ops));
        }

        // Keyboard shortcuts (F frame, Ctrl+D duplicate) and the Hierarchy frame request.
        // Evaluated after every widget above so the active-item/popup state is this frame's;
        // a key never acts while a text field, any active item, an open popup or a gizmo drag
        // owns the input (ADR-0018 section 3).
        const ImGuiIO& frame_io = ImGui::GetIO();
        const bool shortcuts_open = !frame_io.WantTextInput && !ImGui::IsAnyItemActive() &&
                                    !ImGuizmo::IsUsing() &&
                                    !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId |
                                                                     ImGuiPopupFlags_AnyPopupLevel);
        const bool duplicate_key = shortcuts_open && frame_io.KeyCtrl && !frame_io.KeyAlt &&
                                   !frame_io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_D, false);
        // Undo/redo: Ctrl+Z undoes, Ctrl+Y and Ctrl+Shift+Z redo (same gating as every shortcut).
        const bool undo_key = shortcuts_open && frame_io.KeyCtrl && !frame_io.KeyAlt &&
                              !frame_io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z, false);
        const bool redo_key = shortcuts_open && frame_io.KeyCtrl && !frame_io.KeyAlt &&
                              ((!frame_io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Y, false)) ||
                               (frame_io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z, false)));
        if (undo_key) {
            undo_action();
        } else if (redo_key) {
            redo_action();
        }
        if (duplicate_key) {
            duplicate_action();
        }
        // Ctrl+P toggles Play and Stop (ADR-0026 section 5), after the panels like the menu.
        const bool play_key = shortcuts_open && frame_io.KeyCtrl && !frame_io.KeyAlt &&
                              !frame_io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_P, false);
        if (play_key) {
            const editor::MenuState play_state = current_menu_state();
            static_cast<void>(editor::execute_menu_command(editor::play_toggle_command(play_state),
                                                           play_state, menu_ops));
        }

        // Frame Selected: the F key (no Ctrl/Alt) or the Hierarchy context entry.
        const bool frame_key = shortcuts_open && !frame_io.KeyCtrl && !frame_io.KeyAlt &&
                               ImGui::IsKeyPressed(ImGuiKey_F, false);
        if (hierarchy_actions.frame_selected || frame_key) {
            frame_action();
        }

        ImGui::Render();

        // The rendered view's CPU frame stage (draw list, camera at the extent actually rendered,
        // lights), before the GPU frame. The renderer owns the single lighting-pass state, so no
        // other view is drawn.
        editor::ViewportPanel* rendered_panel =
            rendered_view.has_value() ? view_panels[static_cast<std::size_t>(*rendered_view)].get()
                                      : nullptr;
        core::Mat4 render_view = camera_view;
        core::Mat4 render_projection = camera_projection;
        if (rendered_panel != nullptr) {
            core::Camera render_camera = view_camera;
            render_camera.aspect = static_cast<float>(rendered_panel->width()) /
                                   static_cast<float>(rendered_panel->height());
            render_view = render_camera.view();
            render_projection =
                core::perspective(render_camera.fov_radians, render_camera.aspect,
                                  render_camera.near_plane, render_camera.far_plane);
            // Play's moved roots and their children draw at their display poses (ADR-0030
            // section 5); the registry keeps the tick state for everything else.
            display_world.rebuild(editor_scene->registry(), play_session.display_poses(),
                                  play_session.display_alpha());
            editor::collect_scene_draws(editor_scene->registry(), asset_manager, *rendered_view,
                                        draw_material, error_draw_material, draw_list,
                                        &display_world);
            editor::append_light_marker_draws(editor_scene->registry(), asset_manager,
                                              render_camera.position, draw_material, draw_list);
            scene_renderer::EnvironmentFrame environment_frame =
                environment_state.frame(*editor_scene);
            environment_frame.background =
                editor::background_for_view(*rendered_view, environment_frame.background);
            const std::optional<aurore::lighting::AtmosphereSettings> atmosphere =
                editor::atmosphere_settings_for(*editor_scene);
            const std::optional<aurore::lighting::FogSettings> fog =
                editor::fog_settings_for(*editor_scene);
            // The stored plants, culled and drawn on the GPU (0038:T003).
            // The renderer's clock: the editor's outside Play, the Play clock in it (0038:T003a).
            const double scene_seconds = play_session.playing()
                                             ? play_clock_origin + play_session.simulation_seconds()
                                             : editor_seconds();
            // The grass parts around the character in Play (ADR-0037 section 6, 0038:T003b).
            const ecs::Entity character = play_session.character_entity();
            if (play_session.playing() && editor_scene->registry().valid(character) &&
                editor_scene->registry().has<ecs::Transform>(character) &&
                editor_scene->registry().has<ecs::CharacterController>(character)) {
                const core::Vec3 feet =
                    editor_scene->registry().get<ecs::Transform>(character).position;
                grass_trail.record(
                    feet.x, feet.z,
                    editor_scene->registry().get<ecs::CharacterController>(character).radius,
                    scene_seconds);
            } else {
                grass_trail.reset();
            }
            const std::vector<scene_renderer::GrassPusher> grass_pushers =
                grass_trail.pushers(scene_seconds);
            // The stored plants, culled and drawn on the GPU (0038:T003), and the grass.
            const scene_renderer::VegetationInput* vegetation = vegetation_feed.update(
                editor_scene->registry(), asset_manager, *rendered_view, draw_material,
                error_draw_material, editor_scene->wind(),
                editor::GrassFrame{.material = grass_draw_material, .pushers = grass_pushers});
            renderer->begin_frame(scene_renderer::FrameInput{
                .camera = render_camera,
                .render_width = static_cast<std::uint32_t>(rendered_panel->width()),
                .render_height = static_cast<std::uint32_t>(rendered_panel->height()),
                .lights = light_feed.lights,
                .draws = draw_list,
                .terrain = terrain_feed.input(*rendered_view),
                .vegetation = vegetation,
                .shadows_enabled =
                    editor::shadows_for_view(*rendered_view, light_feed.sun_casts_shadows),
                // The orbit view keeps the 100 m background fog of its former far plane; Play's
                // follow camera fogs it to its authored far plane, as before (ADR-0036 section 4).
                .background_fog_distance =
                    follow_camera.has_value() ? 0.0F : editor::kEditorBackgroundFogDistance,
                .environment = environment_frame,
                .ev100 = editor_scene->exposure().ev100,
                .atmosphere = atmosphere.has_value() ? &*atmosphere : nullptr,
                .fog = fog.has_value() ? &*fog : nullptr,
                .reset_fog_history = std::exchange(reset_fog_history, false),
                .time_seconds = scene_seconds,

                .sky_background = editor::background_for_view(*rendered_view, true),
                .debug_heatmap = false,
            });
            // A mesh without an attribute stream is not drawn (ADR-0020 section 3); say so once
            // per change rather than every frame.
            const std::uint32_t skipped_draws = renderer->frame_stats().draws_skipped;
            if (skipped_draws != last_skipped_draws) {
                AURORE_LOG_WARN("Editor", "{} mesh draw(s) skipped: no normal/UV attribute stream",
                                skipped_draws);
                last_skipped_draws = skipped_draws;
            }
            // Ignored lights (a second sun, more point lights than the array holds) and skipped
            // ones are logged once per change, like the skipped draws above.
            const std::string light_warning_now = editor::light_warning_text(make_light_summary());
            if (light_warning_now != last_light_warning) {
                if (!light_warning_now.empty()) {
                    AURORE_LOG_WARN("Editor", "Lights: {}", light_warning_now);
                }
                last_light_warning = light_warning_now;
            }
        }

        asset_preview->prepare_frame();
        const bool submitted = device->render_frame([&](rhi::CommandList& cmd) {
            // The preview image (at most one) before the views' passes; the preview renderer
            // writes none of the scene renderer's device-global state.
            asset_preview->record(cmd);
            for (const auto& panel : view_panels) {
                panel->render(cmd, panel.get() == rendered_panel ? renderer.get() : nullptr,
                              render_view, render_projection, selection.scene_epoch(),
                              view_distance);
            }

            const float clear_color[4] = {0.08F, 0.08F, 0.10F, 1.0F};
            cmd.begin_rendering(clear_color);
            ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(),
                                            rhi::vulkan::command_buffer_handle(cmd));
            cmd.end_rendering();
        });
        asset_preview->finish_frame(submitted);
        for (const auto& panel : view_panels) {
            panel->finish_frame(submitted);
        }
    });

    // Closing never leaves the cursor trapped or hidden (the window also releases on close).
    if (play_capture.captured()) {
        release_capture(editor::CaptureRelease::WindowLost);
    }
    // Quitting while playing stops first: the authored scene is restored (ADR-0026 section 6).
    static_cast<void>(play_session.stop(editor_scene, selection));

    // ADR-0021 section 9: edited materials are written by File > Save; one that was not is
    // reported here (the editor has no exit prompt).
    if (const std::vector<std::string> unsaved = editor::dirty_material_labels(asset_manager);
        !unsaved.empty()) {
        for (const std::string& label : unsaved) {
            AURORE_LOG_WARN("Editor", "Exiting with an unsaved material edit: {}", label);
        }
    }
    device->wait_idle();
    for (auto& panel : view_panels) {
        panel.reset(); // must run before ImGui_ImplVulkan_Shutdown() below.
    }
    // Its descriptor sets and images go before the backend and the device (and the manager whose
    // transient scope it may hold).
    asset_preview.reset();
    device->destroy_buffer(index_buffer);
    device->destroy_buffer(attribute_buffer);
    device->destroy_buffer(vertex_buffer);
    for (const rhi::BufferHandle buffer : marker_buffers) {
        device->destroy_buffer(buffer);
    }
    device->destroy_texture(white_texture);
    renderer.reset();

    ImGui_ImplVulkan_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    AURORE_LOG_INFO("Editor", "Editor exiting cleanly.");
    return 0;
}
