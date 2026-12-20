add_library(aurore_render_graph STATIC
    src/render_graph.cpp
    src/transient_memory.cpp
    src/transient_pool.cpp
)

target_include_directories(aurore_render_graph
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_render_graph
    PUBLIC
        aurore_rhi
)

target_compile_features(aurore_render_graph PUBLIC cxx_std_23)
target_link_libraries(aurore_render_graph PRIVATE aurore_compiler_options)
