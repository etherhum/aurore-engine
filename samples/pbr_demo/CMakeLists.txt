add_executable(pbr_demo
    main.cpp
)

target_link_libraries(pbr_demo
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

# Reuses textured_mesh_demo's existing Slang shaders unchanged (spec
# 0007 - no new shader for this sample, see main.cpp's header comment).
aurore_compile_shaders(pbr_demo
    ENTRY_POINT main
    SOURCES
        "${CMAKE_SOURCE_DIR}/shaders/textured_mesh.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/textured_mesh.frag.slang"
)

target_compile_definitions(pbr_demo
    PRIVATE
        AURORE_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
)

# Copy assets to output folder for convenience when running the binary
# directly.
add_custom_command(TARGET pbr_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:pbr_demo>/assets"
)
