add_executable(textured_mesh_demo
    main.cpp
)

target_link_libraries(textured_mesh_demo
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

# Copy shaders and assets to output folder for convenience when running
# the binary directly (mirrors triangle_demo's pattern).
add_custom_command(TARGET textured_mesh_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/shaders"
        "$<TARGET_FILE_DIR:textured_mesh_demo>/shaders"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:textured_mesh_demo>/assets"
)
