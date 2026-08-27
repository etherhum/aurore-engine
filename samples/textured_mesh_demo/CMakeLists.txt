add_executable(textured_mesh_demo
    main.cpp
)

target_link_libraries(textured_mesh_demo
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

# Compile the Slang shader sources to SPIR-V at build time (T005 shader
# system, per ADR-0007) - loaded directly from the build tree via
# AURORE_SHADERS_DIR (see main.cpp), no more manual/checked-in .spv or
# copy-to-output-dir step for shaders. Assets (textures) still get the
# copy-to-output-dir treatment below.
aurore_compile_shaders(textured_mesh_demo
    ENTRY_POINT main
    SOURCES
        "${CMAKE_SOURCE_DIR}/shaders/textured_mesh.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/textured_mesh.frag.slang"
)

target_compile_definitions(textured_mesh_demo
    PRIVATE
        AURORE_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
        # Debug-only shader hot reload (spec 0005 T008/T016) watches
        # the .slang *source* directory directly (recompiling via
        # engine/shader_system, not by re-running this CMake build) -
        # distinct from AURORE_SHADERS_DIR above, which points at the
        # build-tree *output* directory used for the normal
        # startup load.
        AURORE_SHADER_SOURCE_DIR="${CMAKE_SOURCE_DIR}/shaders"
)

# Copy assets to output folder for convenience when running the binary
# directly.
add_custom_command(TARGET textured_mesh_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:textured_mesh_demo>/assets"
)
