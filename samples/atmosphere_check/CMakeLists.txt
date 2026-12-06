# 0035:T001a (ADR-0033 section 1): real-GPU check of the scene renderer's atmosphere lookups - the
# transmittance and multiple-scattering lookups built in-frame are read back through an
# R32G32_UINT copy pass and compared with the CPU reference (exit 0 = within tolerance). Run with
# validation on, from the repository root.
add_executable(atmosphere_check
    main.cpp
)

target_link_libraries(atmosphere_check
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

aurore_compile_shaders(atmosphere_check
    ENTRY_POINT main
    SOURCES
        "${CMAKE_SOURCE_DIR}/shaders/environment_background.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/atmosphere_check.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/environment_diffuse_projection.comp.slang"
)

target_compile_definitions(atmosphere_check
    PRIVATE
        AURORE_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
)
