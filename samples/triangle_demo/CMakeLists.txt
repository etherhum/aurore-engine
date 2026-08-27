add_executable(triangle_demo
    main.cpp
)

target_link_libraries(triangle_demo
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

# Compile the Slang shader sources to SPIR-V at build time (T005 shader
# system, per ADR-0007) - loaded directly from the build tree via
# AURORE_SHADERS_DIR (see main.cpp), no more manual/checked-in .spv or
# copy-to-output-dir step.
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

