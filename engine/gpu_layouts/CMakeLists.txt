# The C++ side of the GPU layouts (ADR-0043 Decision 3, 0044:T004): one generated header,
# <aurore/gpu_layouts/<module>.hpp>, per Slang module of shaders/layouts/. Slang is the only
# definition; the modules that own a record alias it. Data only: this target links nothing.
set(_layout_modules
    atmosphere
    clouds
    cover
    demo
    environment
    fog
    frame
    leaves
    lighting
    material
    particles
    shadows
    skinning
    terrain
    ui
    vegetation
)

set(_layout_source_dir "${CMAKE_SOURCE_DIR}/shaders/layouts")
set(_probe_dir "${CMAKE_CURRENT_BINARY_DIR}/probes")
set(_header_dir "${CMAKE_CURRENT_BINARY_DIR}/include/aurore/gpu_layouts")
file(MAKE_DIRECTORY "${_probe_dir}" "${_header_dir}")

# Modules import each other, so every header depends on all of them.
set(_layout_sources "${_layout_source_dir}/attributes.slang" "${_layout_source_dir}/packed.slang")
foreach (_module IN LISTS _layout_modules)
    list(APPEND _layout_sources "${_layout_source_dir}/${_module}.slang")
endforeach()

set(_headers "")
foreach (_module IN LISTS _layout_modules)
    set(_source "${_layout_source_dir}/${_module}.slang")
    set(_probe "${_probe_dir}/${_module}")
    set(_header "${_header_dir}/${_module}.hpp")
    # The matrix layout flag is the shaders' own (cmake/AuroreShaders.cmake).
    add_custom_command(
        OUTPUT "${_header}"
        COMMAND aurore_gpu_layout_gen probe "${_source}" "${_probe}.slang"
        COMMAND "${AURORE_SLANGC_EXECUTABLE}" "${_probe}.slang"
            -target spirv -profile spirv_1_6 -entry main -matrix-layout-row-major
            -I "${CMAKE_SOURCE_DIR}/shaders" -reflection-json "${_probe}.json" -o "${_probe}.spv"
        COMMAND aurore_gpu_layout_gen emit "${_source}" "${_probe}.json" "${_header}"
        DEPENDS ${_layout_sources} aurore_gpu_layout_gen
        BYPRODUCTS "${_probe}.slang" "${_probe}.json" "${_probe}.spv"
        COMMENT "gpu layouts: ${_module}.slang -> ${_module}.hpp"
        VERBATIM
    )
    list(APPEND _headers "${_header}")
endforeach()
add_custom_target(aurore_gpu_layouts_generate DEPENDS ${_headers})

add_library(aurore_gpu_layouts INTERFACE)
target_include_directories(aurore_gpu_layouts INTERFACE "${CMAKE_CURRENT_BINARY_DIR}/include")
add_dependencies(aurore_gpu_layouts aurore_gpu_layouts_generate)
