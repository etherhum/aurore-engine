find_package(nlohmann_json CONFIG REQUIRED)

add_library(aurore_shader_system STATIC
    src/reflection_json.cpp
    src/permutation.cpp
    src/shader_cache.cpp
    src/shader_library.cpp
)

target_include_directories(aurore_shader_system
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_shader_system
    PUBLIC
        aurore_core
        aurore_rhi
    PRIVATE
        nlohmann_json::nlohmann_json
)

target_compile_features(aurore_shader_system PUBLIC cxx_std_23)
target_link_libraries(aurore_shader_system PRIVATE aurore_compiler_options)

# Process execution and file notifications are host services. The CPU
# library above only handles reflection, permutations, caches and blobs.
add_library(aurore_shader_tools STATIC src/shader_compiler.cpp)
target_link_libraries(aurore_shader_tools PUBLIC aurore_shader_system PRIVATE aurore_compiler_options)
if (WIN32)
    target_sources(aurore_shader_tools PRIVATE src/host_process_win32.cpp src/directory_watcher_win32.cpp)
else()
    target_sources(aurore_shader_tools PRIVATE src/host_process_posix.cpp src/directory_watcher_mac.cpp)
    target_link_libraries(aurore_shader_tools PRIVATE "-framework CoreServices")
    target_compile_definitions(aurore_shader_tools
        PRIVATE
            AURORE_SLANGC_EXECUTABLE="${AURORE_SLANGC_EXECUTABLE}"
            AURORE_DEVELOPER_DIR="${AURORE_DEVELOPER_DIR}")
endif()

# Hot reload (T008, R5) is a Debug-only feature (per ADR-0007/plan.md).
# AURORE_SHADER_HOT_RELOAD_ENABLED gates hot_reload_watcher.hpp's
# declarations to a no-op outside Debug.
if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_sources(aurore_shader_tools PRIVATE src/hot_reload_watcher.cpp)
    target_compile_definitions(aurore_shader_tools PUBLIC AURORE_SHADER_HOT_RELOAD_ENABLED)
endif()
