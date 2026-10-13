find_package(Jolt CONFIG REQUIRED)

add_library(aurore_physics STATIC
    jolt/src/jolt_runtime.cpp
    jolt/src/jolt_physics_backend.cpp
)

target_include_directories(aurore_physics
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_physics
    PUBLIC
        aurore_core
    PRIVATE
        Jolt::Jolt
        aurore_compiler_options
)

target_compile_features(aurore_physics PUBLIC cxx_std_23)
