add_library(aurore_lighting STATIC
    src/atmosphere.cpp
    src/clouds.cpp
    src/fog.cpp
    src/environment.cpp
    src/light_culling.cpp
    src/light_data.cpp
    src/night_sky.cpp
)

target_include_directories(aurore_lighting
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_lighting
    PUBLIC
        aurore_core
        aurore_gpu_layouts
        aurore_rhi
        aurore_render_graph
)

target_compile_features(aurore_lighting PUBLIC cxx_std_23)
target_link_libraries(aurore_lighting PRIVATE aurore_compiler_options)
