find_package(imgui CONFIG REQUIRED)
find_package(imguizmo CONFIG REQUIRED)

add_executable(aurore_editor
    main.cpp
    viewport_panel.cpp
    hierarchy_panel.cpp
    scene_io_panel.cpp
    inspector_panel.cpp
    gizmo.cpp
    selection_state.cpp
    viewport_pick.cpp
    dock_settings.cpp
    dock_layout.cpp
    entity_name.cpp
    edit_history.cpp
    entity_ops.cpp
    display_world.cpp
    play_session.cpp
    play_input.cpp
    input_panel.cpp
    frame_selection.cpp
    menu_bar.cpp
    menu_bar_draw.cpp
    asset_resolution.cpp
    asset_import.cpp
    demo_scene.cpp
    editor_args.cpp
    builtin_cube.cpp
    scene_draws.cpp
    light_feed.cpp
    light_marker.cpp
    asset_browser.cpp
    asset_browser_panel.cpp
    thumbnail_cache.cpp
    preview_geometry.cpp
    model_preview.cpp
    asset_preview.cpp
    preview_state.cpp
    material_authoring.cpp
    physics_authoring.cpp
    camera_authoring.cpp
    collider_outline.cpp
    placement.cpp
    environment_authoring.cpp
    environment_import.cpp
    environment_state.cpp
    environment_panel.cpp
    fog_authoring.cpp
    sky_authoring.cpp
    sky_panel.cpp
)

# The viewport shaders are owned by the scene renderer module (ADR-0020); the editor compiles none.
target_link_libraries(aurore_editor
    PRIVATE
        aurore_engine
        aurore_compiler_options
        imgui::imgui
        imguizmo::imguizmo
        shell32
)

target_compile_definitions(aurore_editor
    PRIVATE
        AURORE_EDITOR_WHITE_TEXTURE="${CMAKE_SOURCE_DIR}/assets/textures/white_1x1.png"
        AURORE_DEFAULT_PROJECT_DIR="${CMAKE_SOURCE_DIR}/projects/Sandbox"
)
