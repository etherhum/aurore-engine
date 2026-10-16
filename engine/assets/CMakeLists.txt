find_package(nlohmann_json CONFIG REQUIRED)

# tinygltf (spec 0014-asset-pipeline-foundation, human-approved
# 2026-09-16) ships no CMake package config - unlike stb's port, which
# provides its own FindStb.cmake, tinygltf's portfile only installs raw
# headers. find_path() mirrors FindStb.cmake's own underlying mechanism.
find_path(TINYGLTF_INCLUDE_DIR NAMES tiny_gltf.h)
if(NOT TINYGLTF_INCLUDE_DIR)
    message(FATAL_ERROR "tinygltf headers not found - is the vcpkg 'tinygltf' port installed?")
endif()

add_library(aurore_assets STATIC
    src/asset_id.cpp
    src/asset_metadata.cpp
    src/asset_catalog.cpp
    src/project.cpp
    src/gltf_mesh_importer.cpp
    src/asset_manager.cpp
)

target_include_directories(aurore_assets
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${TINYGLTF_INCLUDE_DIR}
)

target_link_libraries(aurore_assets
    PUBLIC
        aurore_core
        aurore_rhi
        nlohmann_json::nlohmann_json
)

target_compile_features(aurore_assets PUBLIC cxx_std_23)
target_link_libraries(aurore_assets PRIVATE aurore_compiler_options)
