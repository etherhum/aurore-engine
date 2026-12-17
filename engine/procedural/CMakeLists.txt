add_library(aurore_procedural STATIC
    src/terrain_generation.cpp
    src/vegetation_scatter.cpp
)

target_include_directories(aurore_procedural PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(aurore_procedural
    PUBLIC
        aurore_world
    PRIVATE
        aurore_compiler_options
)
target_compile_features(aurore_procedural PUBLIC cxx_std_23)
