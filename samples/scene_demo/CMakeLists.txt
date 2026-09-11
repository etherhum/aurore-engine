add_executable(scene_demo
    main.cpp
)

target_link_libraries(scene_demo
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

aurore_compile_shaders(scene_demo
    ENTRY_POINT main
    SOURCES
        "${CMAKE_SOURCE_DIR}/shaders/scene_demo.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/scene_demo.frag.slang"
)

target_compile_definitions(scene_demo
    PRIVATE
        AURORE_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
)
