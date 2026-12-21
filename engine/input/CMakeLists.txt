# engine/input - named input actions over platform devices (spec
# 0030-input-actions, ADR-0027 section 1). Links core and platform only: no
# ECS, physics, editor or ImGui concept.

add_library(aurore_input STATIC
    src/actions.cpp
)

target_include_directories(aurore_input
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_input
    PUBLIC
        aurore_core
        aurore_platform_common
)

target_compile_features(aurore_input PUBLIC cxx_std_23)
target_link_libraries(aurore_input PRIVATE aurore_compiler_options)
