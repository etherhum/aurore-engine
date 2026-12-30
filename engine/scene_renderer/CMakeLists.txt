# Reusable scene renderer (ADR-0020, 0021:T001a): the lit mesh pipelines, light culling and
# cascade shadow orchestration extracted from samples/lighting_demo. No dependency on ecs,
# scene, assets or the editor: its input is a flat camera + light list + draw list.
add_library(aurore_scene_renderer STATIC
    src/cover_logic.cpp
    src/environment_builder.cpp
    src/environment_passes.cpp
    src/exposure_logic.cpp
    src/features/atmosphere_feature.cpp
    src/features/caster_content.cpp
    src/features/cloud_feature.cpp
    src/features/cover_feature.cpp
    src/features/exposure_feature.cpp
    src/features/fog_feature.cpp
    src/features/grass_feature.cpp
    src/features/leaf_feature.cpp
    src/features/light_culling_feature.cpp
    src/features/mesh_pipelines.cpp
    src/features/particle_feature.cpp
    src/features/post_feature.cpp
    src/features/scene_opaque_feature.cpp
    src/features/shadow_feature.cpp
    src/features/skinning_feature.cpp
    src/features/spot_shadow_feature.cpp
    src/features/sky_environment_feature.cpp
    src/features/terrain_feature.cpp
    src/features/vegetation_feature.cpp
    src/leaf_logic.cpp
    src/particle_logic.cpp
    src/quality.cpp
    src/scene_logic.cpp
    src/skinning_logic.cpp
    src/spot_shadow_logic.cpp
    src/vegetation_logic.cpp
    src/grass_logic.cpp
    src/scene_renderer.cpp
)

target_include_directories(aurore_scene_renderer
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_scene_renderer
    PUBLIC
        aurore_core
        aurore_gpu_layouts
        aurore_rhi
        aurore_render_graph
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
        "${CMAKE_SOURCE_DIR}/shaders/skinning.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/shadow_alpha.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/shadow_alpha.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/terrain.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/terrain.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/environment_background.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/environment_background.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/post_process.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/environment_equirect_to_cube.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/environment_cube_downsample.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/environment_prefilter.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/environment_brdf_lookup.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/atmosphere_transmittance.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/atmosphere_multi_scattering.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/atmosphere_sky_view.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/atmosphere_aerial_perspective.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/atmosphere_sky_cube.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/environment_diffuse_projection.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/cloud_noise.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/cloud_map.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/cloud_thin_map.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/cloud_march.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/cloud_history.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/cloud_shadow.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/cloud_shadow_blur.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/cloud_sky_cube.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/sky_light_fade.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/exposure_histogram.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/exposure_adapt.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/fog_inject.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/fog_integrate.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/vegetation_cull.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/foliage_mesh.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/foliage_shadow.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/foliage_shadow_alpha.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/grass_generate.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/grass.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/grass_shadow.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/cover_view.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/leaves.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/leaves.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/leaves.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/particles.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/particles.vert.slang"
        "${CMAKE_SOURCE_DIR}/shaders/particles.frag.slang"
)

target_compile_definitions(aurore_scene_renderer
    PRIVATE
        AURORE_SCENE_RENDERER_SHADERS_DIR="${CMAKE_CURRENT_BINARY_DIR}/shaders"
)
