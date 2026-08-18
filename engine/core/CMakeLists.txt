find_package(spdlog CONFIG REQUIRED)

add_library(aurore_core STATIC
    src/logging.cpp
    src/tracked_allocator.cpp
    src/job_system.cpp
)

target_include_directories(aurore_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_core
    PUBLIC
        spdlog::spdlog
)

target_compile_features(aurore_core PUBLIC cxx_std_23)
target_link_libraries(aurore_core PRIVATE aurore_compiler_options)

if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_compile_definitions(aurore_core PUBLIC AURORE_TRACKED_ALLOCATOR_ENABLED)
endif()
