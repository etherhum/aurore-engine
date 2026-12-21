# Render-side residency (ADR-0045 Decision 4): the GPU objects of the assets the CPU-only asset
# database decodes.
add_library(aurore_residency STATIC
    src/mesh_upload.cpp
    src/residency_manager.cpp
)

target_include_directories(aurore_residency
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_residency
    PUBLIC
        aurore_core
        aurore_assets
        aurore_rhi
        aurore_materials
)

target_compile_features(aurore_residency PUBLIC cxx_std_23)
target_link_libraries(aurore_residency PRIVATE aurore_compiler_options)
