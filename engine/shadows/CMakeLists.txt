add_library(aurore_shadows STATIC
    src/cascade_data.cpp
)

target_include_directories(aurore_shadows
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_shadows
    PUBLIC
        aurore_core
        aurore_gpu_layouts
        aurore_rhi
        aurore_render_graph
)

target_compile_features(aurore_shadows PUBLIC cxx_std_23)
target_link_libraries(aurore_shadows PRIVATE aurore_compiler_options)
