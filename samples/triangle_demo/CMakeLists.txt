add_executable(triangle_demo
    main.cpp
)

target_link_libraries(triangle_demo
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

# Compile the Slang shader sources at build time (T005 shader system, per
# ADR-0007) - loaded by name from the build tree's manifest in
# AURORE_SHADERS_DIR (see main.cpp).
aurore_compile_shaders(triangle_demo
    ENTRY_POINT main
    SOURCES
        "${CMAKE_SOURCE_DIR}/shaders/triangle.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/triangle.frag.slang"
)

target_compile_definitions(triangle_demo
    PRIVATE
        AURORE_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
)

