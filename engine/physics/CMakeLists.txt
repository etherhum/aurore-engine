add_library(aurore_physics_types INTERFACE)
target_include_directories(aurore_physics_types INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/types/include)
target_link_libraries(aurore_physics_types INTERFACE aurore_core)

find_package(Jolt CONFIG REQUIRED)

add_library(aurore_physics STATIC
    jolt/src/jolt_runtime.cpp
    jolt/src/jolt_jobs.cpp
    jolt/src/jolt_physics_backend.cpp
)

target_include_directories(aurore_physics
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_physics
    PUBLIC
        aurore_core
        aurore_physics_types
    PRIVATE
        Jolt::Jolt
        aurore_compiler_options
)

target_compile_features(aurore_physics PUBLIC cxx_std_23)
