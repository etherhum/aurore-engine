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
    frame_selection.cpp
    menu_bar.cpp
    menu_bar_draw.cpp
    asset_resolution.cpp
    asset_import.cpp
    demo_scene.cpp
    editor_args.cpp
)

target_link_libraries(aurore_editor
    PRIVATE
        aurore_engine
        aurore_compiler_options
        imgui::imgui
        imguizmo::imguizmo
        shell32
)

aurore_compile_shaders(aurore_editor
    ENTRY_POINT main
    SOURCES
        "${CMAKE_SOURCE_DIR}/shaders/editor_viewport.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/editor_viewport.frag.slang"
)

target_compile_definitions(aurore_editor
    PRIVATE
        AURORE_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
        AURORE_DEFAULT_PROJECT_DIR="${CMAKE_SOURCE_DIR}/projects/Sandbox"
)
