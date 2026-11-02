add_executable(lighting_demo
    main.cpp
)

target_link_libraries(lighting_demo
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

# The lit pipelines, the light-culling compute shader and the shadow shaders now belong to
# aurore_scene_renderer (0021:T001a, ADR-0020), which compiles them at build time; this sample
# loads none directly.

# Copy assets to output folder for convenience when running the binary
# directly.
add_custom_command(TARGET lighting_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:lighting_demo>/assets"
)
