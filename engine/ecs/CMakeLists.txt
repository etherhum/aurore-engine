add_library(aurore_ecs STATIC
    src/ecs.cpp
    src/name.cpp
)

target_include_directories(aurore_ecs
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_ecs
    PUBLIC
        aurore_core
        aurore_materials
        aurore_assets
        aurore_physics
)

target_compile_features(aurore_ecs PUBLIC cxx_std_23)
target_link_libraries(aurore_ecs PRIVATE aurore_compiler_options)
