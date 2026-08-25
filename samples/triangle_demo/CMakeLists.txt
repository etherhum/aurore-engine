add_executable(triangle_demo
    main.cpp
)

target_link_libraries(triangle_demo
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

# Copy shaders to output folder for convenience when running the binary
add_custom_command(TARGET triangle_demo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/shaders"
        "$<TARGET_FILE_DIR:triangle_demo>/shaders"
)
