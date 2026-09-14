find_package(imgui CONFIG REQUIRED)

add_executable(aurore_editor
    main.cpp
    viewport_panel.cpp
    hierarchy_panel.cpp
    scene_io_panel.cpp
)

target_link_libraries(aurore_editor
    PRIVATE
        aurore_engine
        aurore_compiler_options
        imgui::imgui
)

aurore_compile_shaders(aurore_editor
    ENTRY_POINT main
    SOURCES
        "${CMAKE_SOURCE_DIR}/shaders/scene_demo.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/scene_demo.frag.slang"
)

target_compile_definitions(aurore_editor
    PRIVATE
        AURORE_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
)
