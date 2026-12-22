add_library(aurore_physics_types INTERFACE)
target_include_directories(aurore_physics_types INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/types/include)
target_link_libraries(aurore_physics_types INTERFACE aurore_core)

find_package(Jolt CONFIG REQUIRED)

# clang-ubsan is a Debug build that links the Release Jolt. $<CONFIG:Debug> also matches the
# consumer's own configuration (CMake policy CMP0199), so Jolt's package would turn on JPH_DEBUG
# and its asserts, which the Release library does not contain.
if (CMAKE_MAP_IMPORTED_CONFIG_DEBUG MATCHES "^Release(;|$)")
    get_target_property(_jolt_definitions Jolt::Jolt INTERFACE_COMPILE_DEFINITIONS)
    list(REMOVE_ITEM _jolt_definitions "$<$<CONFIG:Debug>:JPH_DEBUG>")
    set_property(TARGET Jolt::Jolt PROPERTY INTERFACE_COMPILE_DEFINITIONS "${_jolt_definitions}")
endif()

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
