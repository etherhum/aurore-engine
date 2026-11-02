# Reusable scene renderer (ADR-0020, 0021:T001a): the lit mesh pipelines, light culling and
# cascade shadow orchestration extracted from samples/lighting_demo. No dependency on ecs,
# scene, assets or the editor: its input is a flat camera + light list + draw list.
add_library(aurore_scene_renderer STATIC
    src/scene_logic.cpp
    src/scene_renderer.cpp
)

target_include_directories(aurore_scene_renderer
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_scene_renderer
    PUBLIC
        aurore_core
        aurore_rhi
        aurore_lighting
        aurore_shadows
    PRIVATE
        aurore_shader_system
)

target_compile_features(aurore_scene_renderer PUBLIC cxx_std_23)
target_link_libraries(aurore_scene_renderer PRIVATE aurore_compiler_options)

# The module owns the shaders it loads (every permutation the renderer or the samples use is
# compiled at build time) and bakes their build-tree directory in as the default
# SceneRendererDesc::shader_directory, like the samples bake AURORE_SHADERS_DIR.
aurore_compile_shaders(aurore_scene_renderer
    ENTRY_POINT main
    SOURCES
        "${CMAKE_SOURCE_DIR}/shaders/textured_mesh.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/textured_mesh.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/light_culling.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/shadow_depth.vert.slang"
)

target_compile_definitions(aurore_scene_renderer
    PRIVATE
        AURORE_SCENE_RENDERER_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
)
