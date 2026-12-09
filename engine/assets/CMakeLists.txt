find_package(nlohmann_json CONFIG REQUIRED)
# stb_image.h is only declared here (texture decode, 0022:T002, ADR-0021 section 1); the single
# STB_IMAGE_IMPLEMENTATION translation unit stays in aurore_rhi (vulkan/src/stb_image_impl.cpp).
find_package(Stb REQUIRED)

# mikktspace (0022:T003, ADR-0021 section 5, human-approved 2026-11-03): the vcpkg port installs
# a CMake config exporting mikktspace::mikktspace (a C library, linked privately: only the tangent
# generation translation unit includes its header).
find_package(mikktspace CONFIG REQUIRED)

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
    src/tangent_generation.cpp
    src/texture_asset.cpp
    src/environment_asset.cpp
    src/height_image.cpp
    src/material_asset.cpp
    src/asset_manager.cpp
    src/asset_preview.cpp
)

target_include_directories(aurore_assets
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${TINYGLTF_INCLUDE_DIR}
        ${Stb_INCLUDE_DIR}
)

target_link_libraries(aurore_assets
    PUBLIC
        aurore_core
        aurore_rhi
        aurore_materials
        nlohmann_json::nlohmann_json
    PRIVATE
        mikktspace::mikktspace
)

target_compile_features(aurore_assets PUBLIC cxx_std_23)
target_link_libraries(aurore_assets PRIVATE aurore_compiler_options)
