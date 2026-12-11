include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

FetchContent_Declare(
    catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        fa43b77429ba76c462b1898d6cd2f2d7a9416b14 # v3.7.1, official annotated tag resolved 2026-10-09
)
FetchContent_MakeAvailable(catch2)

if (AURORE_ENABLE_ASAN)
    # MSVC STL container annotations must agree across linked static objects.
    # Instrument the fetched test harness too; do not disable annotations or
    # impose project warning policy on this third-party library.
    foreach (_catch_target Catch2 Catch2WithMain)
        target_compile_options(${_catch_target} PRIVATE
            -fsanitize=address /clang:-fno-omit-frame-pointer)
    endforeach()
endif()

add_executable(aurore_tests
    smoke_test.cpp
    test_frame_allocator.cpp
    test_tracked_allocator.cpp
    test_job_system.cpp
    test_input.cpp
    test_input_actions.cpp
    test_tick_clock.cpp
    test_file_dialog_args.cpp
    test_rhi_types.cpp
    test_sampled_image.cpp
    test_compute_job.cpp
    test_rhi_volumes.cpp
    test_render_graph.cpp
    test_deletion_queue.cpp
    test_shader_reflection.cpp
    test_shader_permutation.cpp
    test_shader_compiler.cpp
    test_shader_cache.cpp
    test_hot_reload_watcher.cpp
    test_shader_ports.cpp
    test_material_params.cpp
    test_material_instance.cpp
    test_light_data.cpp
    test_atmosphere.cpp
    test_fog.cpp
    test_vegetation_data.cpp
    test_vegetation_scatter.cpp
    test_vegetation_collision.cpp
    test_environment_lighting.cpp
    test_environment_filtering.cpp
    test_environment_builder.cpp
    test_shadow_cascade_data.cpp
    test_cascade_math.cpp
    test_cascade_view_projection.cpp
    test_scene_renderer.cpp
    test_scene_renderer_frame.cpp
    test_scene_renderer_atmosphere.cpp
    test_scene_renderer_post.cpp
    test_scene_renderer_fog.cpp
    test_entity.cpp
    test_sparse_set.cpp
    test_registry.cpp
    test_view.cpp
    test_components.cpp
    test_scene_hierarchy.cpp
    test_world_transform.cpp
    test_component_serialization.cpp
    test_scene_save_load.cpp
    test_scene_migration.cpp
    test_terrain.cpp
    test_terrain_collision.cpp
    test_terrain_drawing.cpp
    test_vegetation_drawing.cpp
    test_grass.cpp
    test_asset_id.cpp
    test_asset_metadata.cpp
    test_project.cpp
    test_asset_catalog.cpp
    test_asset_manager_resolve.cpp
    test_asset_kinds.cpp
    test_texture_asset.cpp
    test_environment_asset.cpp
    test_material_asset.cpp
    test_resident_assets.cpp
    test_preview_loads.cpp
    test_sandbox_content.cpp
    test_tangent_generation.cpp
    test_gltf_tangents.cpp
    test_physics_backend.cpp
    test_physics_character.cpp
    test_physics_sphere_cast.cpp
    test_character_system.cpp
    test_camera_system.cpp
    test_character_course.cpp
    test_starter_scene.cpp
    test_terrain_scene.cpp
    test_vegetation_scene.cpp
    test_display_poses.cpp
    test_physics_sync.cpp
    test_physics_eligibility.cpp
    test_camera_component.cpp
    test_editor_selection.cpp
    ../editor/selection_state.cpp
    test_editor_viewport_pick.cpp
    ../editor/viewport_pick.cpp
    test_editor_dock_settings.cpp
    ../editor/dock_settings.cpp
    test_name.cpp
    test_editor_entity_name.cpp
    ../editor/entity_name.cpp
    test_editor_edit_history.cpp
    ../editor/edit_history.cpp
    test_editor_entity_ops.cpp
    ../editor/entity_ops.cpp
    test_editor_play_session.cpp
    test_editor_play_editing.cpp
    ../editor/play_session.cpp
    test_editor_play_input.cpp
    ../editor/play_input.cpp
    test_editor_frame_selection.cpp
    ../editor/frame_selection.cpp
    test_editor_menu_bar.cpp
    ../editor/menu_bar.cpp
    test_editor_asset_resolution.cpp
    ../editor/asset_resolution.cpp
    ../editor/demo_scene.cpp
    test_editor_args.cpp
    ../editor/editor_args.cpp
    test_editor_asset_import.cpp
    ../editor/asset_import.cpp
    test_editor_environment_import.cpp
    ../editor/environment_import.cpp
    test_editor_scene_draws.cpp
    ../editor/scene_draws.cpp
    test_editor_display_world.cpp
    ../editor/display_world.cpp
    test_editor_builtin_cube.cpp
    ../editor/builtin_cube.cpp
    test_editor_light_feed.cpp
    ../editor/light_feed.cpp
    test_editor_terrain_feed.cpp
    test_editor_vegetation_feed.cpp
    ../editor/terrain_feed.cpp
    ../editor/vegetation_feed.cpp
    test_editor_light_marker.cpp
    ../editor/light_marker.cpp
    test_editor_material_authoring.cpp
    ../editor/material_authoring.cpp
    test_editor_collider_outline.cpp
    ../editor/collider_outline.cpp
    test_editor_physics_authoring.cpp
    test_editor_character_authoring.cpp
    ../editor/physics_authoring.cpp
    test_editor_camera_authoring.cpp
    ../editor/camera_authoring.cpp
    test_editor_asset_browser.cpp
    ../editor/asset_browser.cpp
    test_editor_thumbnail_cache.cpp
    ../editor/thumbnail_cache.cpp
    test_editor_preview_state.cpp
    ../editor/preview_state.cpp
    test_editor_preview_geometry.cpp
    ../editor/preview_geometry.cpp
    test_editor_model_preview.cpp
    ../editor/model_preview.cpp
    test_editor_placement.cpp
    ../editor/placement.cpp
    test_editor_environment.cpp
    ../editor/environment_authoring.cpp
    ../editor/environment_state.cpp
    test_editor_sky.cpp
    ../editor/sky_authoring.cpp
    test_editor_fog.cpp
    ../editor/fog_authoring.cpp
    test_editor_terrain_authoring.cpp
    ../editor/terrain_authoring.cpp
    test_editor_terrain_paint.cpp
    test_editor_terrain_sculpt.cpp
    ../editor/terrain_sculpt.cpp
    test_editor_vegetation_authoring.cpp
    ../editor/vegetation_authoring.cpp
    test_mesh_bounds.cpp
    test_gltf_import.cpp
    test_asset_import_project.cpp
)

target_compile_definitions(aurore_tests
    PRIVATE
        AURORE_SHADER_SYSTEM_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/engine/shader_system/tests/fixtures"
        AURORE_SHADERS_DIR="${CMAKE_SOURCE_DIR}/shaders"
        AURORE_DEFAULT_PROJECT_DIR="${CMAKE_SOURCE_DIR}/projects/Sandbox"
        AURORE_GLTF_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/gltf"
        AURORE_IMAGE_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/images"
)

# stb_image_write (the stb port aurore_assets already finds) encodes the merged foliage textures of
# test_vegetation_scene.cpp (0038:T004b); its implementation lives in that test file only.
find_package(Stb REQUIRED)
target_include_directories(aurore_tests SYSTEM PRIVATE ${Stb_INCLUDE_DIR})

target_link_libraries(aurore_tests
    PRIVATE
        aurore_engine
        aurore_compiler_options
        Catch2::Catch2WithMain
)

include(CTest)
include(Catch)
catch_discover_tests(aurore_tests)
