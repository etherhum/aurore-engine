# The automation endpoint (ADR-0040 Decision 1): the commands and JSON-RPC, without the engine, then
# the frame queue over the transport of the host. macOS serves a test fixture with them (0047:T014).
find_package(nlohmann_json CONFIG REQUIRED)
add_library(aurore_automation STATIC automation_rpc.cpp command_registry.cpp)
target_link_libraries(aurore_automation PUBLIC nlohmann_json::nlohmann_json PRIVATE aurore_compiler_options)

add_library(aurore_editor_pipe STATIC automation_pipe.cpp)
target_link_libraries(aurore_editor_pipe PUBLIC aurore_automation PRIVATE aurore_compiler_options)
if (APPLE)
    # Shared with the CLI's end.
    add_library(aurore_automation_socket STATIC automation_socket.cpp)
    target_link_libraries(aurore_automation_socket PRIVATE aurore_compiler_options)
    target_sources(aurore_editor_pipe PRIVATE automation_transport_mac.cpp)
    target_link_libraries(aurore_editor_pipe PUBLIC aurore_automation_socket)
else()
    target_sources(aurore_editor_pipe PRIVATE automation_transport_win32.cpp)
    target_link_libraries(aurore_editor_pipe PRIVATE advapi32)
endif()

# The editor's ImGui-free logic (ADR-0040 Decision 6, 0041:T001): built once and linked by
# the editor and the tests, which no longer compile these sources themselves. It has no
# ImGui dependency, so the tests build it even when the editor executable is off.
add_library(aurore_editor_core STATIC
    animation_preview.cpp
    character_animation.cpp
    animator_authoring.cpp
    asset_browser.cpp
    asset_import.cpp
    asset_resolution.cpp
    scene_assets.cpp
    automation_commands.cpp
    session_commands.cpp
    builtin_cube.cpp
    camera_authoring.cpp
    cloud_authoring.cpp
    collider_outline.cpp
    demo_scene.cpp
    display_world.cpp
    dock_settings.cpp
    edit_history.cpp
    editor_args.cpp
    scenario.cpp
    entity_commands.cpp
    entity_name.cpp
    entity_ops.cpp
    environment_authoring.cpp
    environment_import.cpp
    environment_state.cpp
    fog_authoring.cpp
    frame_selection.cpp
    keymap.cpp
    light_feed.cpp
    light_marker.cpp
    light_outline.cpp
    log_view.cpp
    material_authoring.cpp
    menu_bar.cpp
    unsaved_work.cpp
    model_preview.cpp
    particle_authoring.cpp
    physics_authoring.cpp
    placement.cpp
    play_input.cpp
    play_session.cpp
    preview_geometry.cpp
    preview_state.cpp
    scene_clock.cpp
    scene_draws.cpp
    selection_state.cpp
    sky_authoring.cpp
    time_authoring.cpp
    terrain_authoring.cpp
    terrain_feed.cpp
    terrain_sculpt.cpp
    thumbnail_cache.cpp
    user_settings.cpp
    vegetation_authoring.cpp
    vegetation_feed.cpp
    view_camera.cpp
    view_png.cpp
    viewport_pick.cpp
    ui/image_registry.cpp
    weather_authoring.cpp
)

find_package(Stb REQUIRED)
target_include_directories(aurore_editor_core SYSTEM PRIVATE ${Stb_INCLUDE_DIR})

target_link_libraries(aurore_editor_core
    PUBLIC
        aurore_automation
        aurore_engine_cpu
    PRIVATE
        aurore_compiler_options
)

# The ImGui renderer over the RHI (0047:T012): the only ImGui-linked library besides the editor.
# Its tests need no editor executable either.
find_package(imgui CONFIG REQUIRED)
find_package(imguizmo CONFIG REQUIRED)
add_subdirectory(ui)
add_subdirectory(kit)

if (NOT AURORE_BUILD_EDITOR)
    return()
endif()

add_executable(aurore_editor
    main.cpp
    editor_app.cpp
    viewport_panel.cpp
    hierarchy_panel.cpp
    inspector_animator.cpp
    inspector_components.cpp
    inspector_fields.cpp
    inspector_material.cpp
    inspector_panel.cpp
    inspector_terrain.cpp
    inspector_vegetation.cpp
    gizmo.cpp
    dock_layout.cpp
    input_panel.cpp
    keys.cpp
    log_panel.cpp
    status_line.cpp
    unsaved_prompt.cpp
    view_toolbar.cpp
    menu_bar_draw.cpp
    command_palette.cpp
    asset_browser_panel.cpp
    asset_preview.cpp
    environment_panel.cpp
    sky_panel.cpp
)

# The viewport shaders are owned by the scene renderer module (ADR-0020); the editor compiles none.
aurore_stage_jobs_runtime(aurore_editor)

target_link_libraries(aurore_editor
    PRIVATE
        aurore_editor_core
        aurore_editor_kit
        aurore_editor_pipe
        aurore_editor_ui
        aurore_engine
        aurore_compiler_options
)
if (APPLE)
    find_package(SDL3 CONFIG REQUIRED)
    target_sources(aurore_editor PRIVATE imgui_platform_mac.cpp)
    target_link_libraries(aurore_editor PRIVATE SDL3::SDL3)
else()
    # The manifest makes the process aware of the scale of each display.
    target_sources(aurore_editor PRIVATE imgui_platform_win32.cpp aurore_editor.manifest)
    target_link_libraries(aurore_editor PRIVATE shell32)
endif()

target_compile_definitions(aurore_editor
    PRIVATE
        AURORE_EDITOR_FONTS_DIR="${CMAKE_SOURCE_DIR}/assets/fonts"
        AURORE_EDITOR_WHITE_TEXTURE="${CMAKE_SOURCE_DIR}/assets/textures/white_1x1.png"
        AURORE_DEFAULT_PROJECT_DIR="${CMAKE_SOURCE_DIR}/projects/Sandbox"
)
