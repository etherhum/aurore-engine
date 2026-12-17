find_package(nlohmann_json CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)

add_library(aurore_core STATIC
    src/asset_id.cpp
    src/fs.cpp
    src/utf8.cpp
    src/logging.cpp
    src/log_ring.cpp
    src/tracked_allocator.cpp
    src/job_system.cpp
)

target_include_directories(aurore_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_core
    PUBLIC
        glm::glm
        nlohmann_json::nlohmann_json
    PRIVATE
        # Behind the logging facade only (ADR-0042 Decision 7): no public header includes it.
        spdlog::spdlog
)

# Vulkan clip space uses a 0..1 depth range (not OpenGL's -1..1) and glm
# defaults to radians already, but depth range must be forced explicitly.
# Public so any consumer of aurore::core's math types gets the same
# clip-space convention (engine/rhi/vulkan assumes it, see camera.hpp).
target_compile_definitions(aurore_core PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE)

target_compile_features(aurore_core PUBLIC cxx_std_23)
target_link_libraries(aurore_core PRIVATE aurore_compiler_options)

if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_compile_definitions(aurore_core PUBLIC AURORE_TRACKED_ALLOCATOR_ENABLED)
endif()
