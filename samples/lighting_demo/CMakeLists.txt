add_executable(lighting_demo
    main.cpp
)

target_link_libraries(lighting_demo
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

# Reuses textured_mesh_demo's existing Slang shaders unchanged, plus
# the new light-culling compute shader (spec 0008).
aurore_compile_shaders(lighting_demo
    ENTRY_POINT main
    SOURCES
        "${CMAKE_SOURCE_DIR}/shaders/textured_mesh.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/textured_mesh.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/light_culling.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/shadow_depth.vert.slang"
)

target_compile_definitions(lighting_demo
    PRIVATE
        AURORE_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
)

# Copy assets to output folder for convenience when running the binary
# directly.
add_custom_command(TARGET lighting_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:lighting_demo>/assets"
)
