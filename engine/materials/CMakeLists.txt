add_library(aurore_materials STATIC
    src/material_instance.cpp
)

target_include_directories(aurore_materials
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_materials
    PUBLIC
        aurore_core
        aurore_gpu_layouts
        aurore_rhi
        aurore_shader_system
        aurore_render_graph
)

target_compile_features(aurore_materials PUBLIC cxx_std_23)
target_link_libraries(aurore_materials PRIVATE aurore_compiler_options)
