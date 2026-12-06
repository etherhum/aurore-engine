# 0035:T001 (ADR-0033 section 2): Vulkan smoke sample of the RHI volume capabilities - a 3D
# storage image and a 2D storage image written each frame by in-frame compute dispatches
# (CommandList::bind_compute_resources), bound as device-global atmosphere lookups
# (Device::bind_atmosphere) and sampled by a full-screen fragment pass, plus a blocking compute
# job that writes a storage buffer once at start. Run with validation on; `--frames N` exits after
# N frames.
add_executable(volume_demo
    main.cpp
)

target_link_libraries(volume_demo
    PRIVATE
        aurore_engine
        aurore_compiler_options
)

aurore_compile_shaders(volume_demo
    ENTRY_POINT main
    SOURCES
        "${CMAKE_SOURCE_DIR}/shaders/environment_background.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/volume_demo.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/volume_demo_seed.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/volume_demo_volume.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/volume_demo_sky.comp.slang"
)

target_compile_definitions(volume_demo
    PRIVATE
        AURORE_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
)
