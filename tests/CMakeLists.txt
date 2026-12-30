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
    if (APPLE)
        set(_frame_pointer -fno-omit-frame-pointer)
    else()
        set(_frame_pointer /clang:-fno-omit-frame-pointer)
    endif()
    foreach (_catch_target Catch2 Catch2WithMain)
        target_compile_options(${_catch_target} PRIVATE -fsanitize=address ${_frame_pointer})
    endforeach()
endif()

# Compile every public RHI header in a consumer with the SDK entry points
# shadowed, even when vcpkg or the Windows SDK makes them visible globally.
set(_neutral_dir "${CMAKE_CURRENT_BINARY_DIR}/neutral")
foreach (_header IN ITEMS vulkan/vulkan.h vulkan/vulkan_core.h vk_mem_alloc.h
        Metal/Metal.hpp Foundation/Foundation.hpp QuartzCore/QuartzCore.hpp Metal/Metal.h)
    file(CONFIGURE OUTPUT "${_neutral_dir}/${_header}" CONTENT "#error Native header in a neutral RHI consumer\n")
endforeach ()
file(GLOB _rhi_headers CONFIGURE_DEPENDS RELATIVE "${PROJECT_SOURCE_DIR}/engine/rhi/include"
    "${PROJECT_SOURCE_DIR}/engine/rhi/include/aurore/rhi/*.hpp")
set(_consumer "")
foreach (_header IN LISTS _rhi_headers)
    string(APPEND _consumer "#include <${_header}>\n")
endforeach ()
file(CONFIGURE OUTPUT "${_neutral_dir}/consumer.cpp" CONTENT "${_consumer}")
add_library(aurore_rhi_consumer OBJECT "${_neutral_dir}/consumer.cpp")
target_include_directories(aurore_rhi_consumer BEFORE PRIVATE "${_neutral_dir}")
target_link_libraries(aurore_rhi_consumer PRIVATE aurore_rhi aurore_compiler_options)

# The same for the portable platform contracts (ADR-0047 Decision 2): no Windows, SDL or AppKit
# header may reach a consumer of engine/platform/include.
set(_platform_neutral_dir "${CMAKE_CURRENT_BINARY_DIR}/platform_neutral")
foreach (_header IN ITEMS windows.h windowsx.h SDL3/SDL.h AppKit/AppKit.h Cocoa/Cocoa.h GameInput.h)
    file(CONFIGURE OUTPUT "${_platform_neutral_dir}/${_header}" CONTENT "#error Native header in a portable platform consumer\n")
endforeach ()
file(GLOB _platform_headers CONFIGURE_DEPENDS RELATIVE "${PROJECT_SOURCE_DIR}/engine/platform/include"
    "${PROJECT_SOURCE_DIR}/engine/platform/include/aurore/platform/*.hpp")
set(_platform_consumer "")
foreach (_header IN LISTS _platform_headers)
    string(APPEND _platform_consumer "#include <${_header}>\n")
endforeach ()
file(CONFIGURE OUTPUT "${_platform_neutral_dir}/consumer.cpp" CONTENT "${_platform_consumer}")
add_library(aurore_platform_consumer OBJECT "${_platform_neutral_dir}/consumer.cpp")
target_include_directories(aurore_platform_consumer BEFORE PRIVATE "${_platform_neutral_dir}")
target_link_libraries(aurore_platform_consumer PRIVATE aurore_platform_common aurore_compiler_options)

# The portable CPU cases, which every platform runs.
add_executable(aurore_cpu_tests
    smoke_test.cpp
    test_frame_allocator.cpp
    test_job_system.cpp
    test_input.cpp
    test_input_actions.cpp
    test_window_events.cpp
    test_tick_clock.cpp
    test_file_dialog_args.cpp
    test_vegetation_data.cpp
    test_vegetation_scatter.cpp
    test_vegetation_collision.cpp
    test_entity.cpp
    test_sparse_set.cpp
    test_registry.cpp
    test_view.cpp
    test_ecs_benchmark.cpp
    test_components.cpp
    test_world_fields.cpp
    test_scene_hierarchy.cpp
    test_world_transform.cpp
    test_component_serialization.cpp
    test_scene_save_load.cpp
    test_scene_save_commit.cpp
    test_scene_migration.cpp
    test_time_of_day.cpp
    test_weather.cpp
    test_terrain.cpp
    test_terrain_collision.cpp
    test_asset_id.cpp
    test_core_fs.cpp
    test_core_utf8.cpp
    test_asset_metadata.cpp
    test_project.cpp
    test_asset_catalog.cpp
    test_texture_asset.cpp
    test_material_asset.cpp
    test_tangent_generation.cpp
    test_gltf_tangents.cpp
    test_physics_backend.cpp
    test_physics_character.cpp
    test_physics_sphere_cast.cpp
    test_character_system.cpp
    test_camera_system.cpp
    test_physics_sync.cpp
    test_physics_eligibility.cpp
    test_camera_component.cpp
    test_name.cpp
    test_log_ring.cpp
    test_mesh_bounds.cpp
    test_gltf_import.cpp
    test_gltf_skin.cpp
    test_animation_sampling.cpp
    test_locomotion.cpp
    test_character_motion.cpp
    test_skinning.cpp
    test_shader_reflection.cpp
    test_shader_permutation.cpp
    test_shader_cache.cpp
    test_shader_library.cpp
    test_rhi_types.cpp
    test_editor_gpu_timing.cpp
    test_sampled_image.cpp
    test_compute_job.cpp
    test_bind_group.cpp
    test_rhi_volumes.cpp
    test_render_graph.cpp
    test_async_compute.cpp
    test_transient_memory.cpp
    test_graph_barriers.cpp
    test_editor_includes.cpp
    test_material_params.cpp
    test_material_instance.cpp
    test_light_culling.cpp
    test_light_data.cpp
    test_atmosphere.cpp
    test_clouds.cpp
    test_fog.cpp
    test_environment_lighting.cpp
    test_environment_filtering.cpp
    test_environment_builder.cpp
    test_shadow_cascade_data.cpp
    test_cascade_math.cpp
    test_cascade_view_projection.cpp
    test_scene_renderer.cpp
    test_scene_renderer_frame.cpp
    test_scene_renderer_atmosphere.cpp
    test_night_sky.cpp
    test_steady_light.cpp
    test_exposure.cpp
    test_scene_renderer_post.cpp
    test_scene_renderer_clouds.cpp
    test_scene_renderer_fog.cpp
    test_particles.cpp
    test_leaves.cpp
    test_cover.cpp
    test_scene_features.cpp
    test_spot_shadows.cpp
    test_terrain_drawing.cpp
    test_vegetation_drawing.cpp
    test_grass.cpp
    test_quality.cpp
    test_scene_assets_resolve.cpp
    test_asset_kinds.cpp
    test_environment_asset.cpp
    test_resident_assets.cpp
    test_residency.cpp
    test_sandbox_content.cpp
    test_character_course.cpp
    test_starter_scene.cpp
    test_cloud_scene.cpp
    test_day_scene.cpp
    test_particle_scene.cpp
    test_spotlight_scene.cpp
    test_terrain_scene.cpp
    test_vegetation_scene.cpp
    test_animation_states.cpp
    test_display_poses.cpp
    test_editor_selection.cpp
    test_editor_viewport_pick.cpp
    test_editor_dock_settings.cpp
    test_editor_keymap.cpp
    test_editor_log_view.cpp
    test_editor_view_camera.cpp
    test_editor_entity_name.cpp
    test_editor_edit_history.cpp
    test_editor_entity_ops.cpp
    test_editor_group_edit.cpp
    test_editor_play_session.cpp
    test_editor_play_editing.cpp
    test_editor_play_input.cpp
    test_editor_frame_selection.cpp
    test_command_registry.cpp
    test_automation_rpc.cpp
    test_automation_commands.cpp
    test_aurore_cli.cpp
    test_mcp_capture.cpp
    test_mcp_stdio.cpp
    test_mcp_tools.cpp
    test_session_commands.cpp
    test_view_png.cpp
    test_entity_commands.cpp
    test_entity_data_commands.cpp
    test_editor_menu_bar.cpp
    test_editor_asset_resolution.cpp
    test_editor_args.cpp
    test_editor_asset_import.cpp
    test_editor_environment_import.cpp
    test_scene_clock.cpp
    test_editor_scene_draws.cpp
    test_editor_display_world.cpp
    test_editor_builtin_cube.cpp
    test_editor_light_feed.cpp
    test_editor_terrain_feed.cpp
    test_editor_vegetation_feed.cpp
    test_editor_light_marker.cpp
    test_editor_light_outline.cpp
    test_editor_material_authoring.cpp
    test_editor_collider_outline.cpp
    test_editor_physics_authoring.cpp
    test_editor_character_authoring.cpp
    test_editor_camera_authoring.cpp
    test_editor_asset_browser.cpp
    test_editor_thumbnail_cache.cpp
    test_editor_preview_state.cpp
    test_editor_preview_geometry.cpp
    test_editor_model_preview.cpp
    test_editor_placement.cpp
    test_editor_ui_images.cpp
    test_editor_environment.cpp
    test_editor_sky.cpp
    test_editor_clouds.cpp
    test_editor_time.cpp
    test_editor_weather.cpp
    test_editor_animation_preview.cpp
    test_editor_character_animation.cpp
    test_editor_particles.cpp
    test_editor_fog.cpp
    test_editor_terrain_authoring.cpp
    test_editor_terrain_paint.cpp
    test_editor_terrain_sculpt.cpp
    test_editor_vegetation_authoring.cpp
    test_mesh_upload.cpp
    test_asset_import_project.cpp
)

target_compile_definitions(aurore_cpu_tests
    PRIVATE
        AURORE_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
        AURORE_DEFAULT_PROJECT_DIR="${CMAKE_SOURCE_DIR}/projects/Sandbox"
        AURORE_GLTF_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/gltf"
        AURORE_IMAGE_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/images"
        AURORE_FLIP_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/flip"
        AURORE_SHADER_SYSTEM_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/engine/shader_system/tests/fixtures"
        AURORE_SHADERS_DIR="${CMAKE_SOURCE_DIR}/shaders"
)
target_link_libraries(aurore_cpu_tests
    PRIVATE
        aurore_editor_core
        aurore_cli_core
        aurore_engine_cpu
        aurore_compiler_options
        Catch2::Catch2WithMain
)

target_include_directories(aurore_cpu_tests BEFORE PRIVATE "${_neutral_dir}")
add_dependencies(aurore_cpu_tests aurore_rhi_consumer aurore_platform_consumer)

# stb_image_write (the stb port aurore_assets already finds) encodes the merged foliage textures of
# test_vegetation_scene.cpp (0038:T004b); its implementation lives in that test file only.
find_package(Stb REQUIRED)
target_include_directories(aurore_cpu_tests SYSTEM PRIVATE ${Stb_INCLUDE_DIR})

add_executable(aurore_shader_tests
    test_host_process.cpp
    test_shader_compiler.cpp
    test_gpu_layouts.cpp
    test_metal_probe.cpp
    test_hot_reload_watcher.cpp
    test_shader_ports.cpp
)
target_compile_definitions(aurore_shader_tests PRIVATE
    AURORE_SHADER_SYSTEM_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/engine/shader_system/tests/fixtures"
    AURORE_SHADERS_DIR="${CMAKE_SOURCE_DIR}/shaders"
    AURORE_GPU_LAYOUT_PROBES_DIR="${CMAKE_BINARY_DIR}/engine/gpu_layouts/probes"
    AURORE_METAL_PROBE_LIST="${CMAKE_SOURCE_DIR}/.specify/specs/0044-backend-neutral-rhi/metal-probe-failures.txt"
)
if (APPLE)
    # The Metal libraries of the build (test_metal_library.cpp).
    target_sources(aurore_shader_tests PRIVATE test_metal_library.cpp)
    target_compile_definitions(aurore_shader_tests PRIVATE
        AURORE_DEVELOPER_DIR="${AURORE_DEVELOPER_DIR}")
endif()
# The shader directories test_gpu_layouts.cpp and test_metal_library.cpp walk: every one whose
# shaders use a layout module.
set(_aurore_shader_dirs "\"${CMAKE_BINARY_DIR}/engine/scene_renderer/shaders\"")
# Shaders that no other target of this configuration builds, compiled here for that walk only.
set(_aurore_layout_shaders "")
if (AURORE_BUILD_SAMPLES)
    foreach (_aurore_sample IN ITEMS atmosphere_check volume_demo)
        string(APPEND _aurore_shader_dirs ", \"${CMAKE_BINARY_DIR}/samples/${_aurore_sample}/shaders\"")
        add_dependencies(aurore_shader_tests ${_aurore_sample}_shaders)
    endforeach ()
else ()
    # Without those samples, the shaders that use the records of layouts/demo.slang.
    list(APPEND _aurore_layout_shaders
        "${CMAKE_SOURCE_DIR}/shaders/atmosphere_check.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/volume_demo.frag.slang"
        "${CMAKE_SOURCE_DIR}/shaders/volume_demo_volume.comp.slang"
        "${CMAKE_SOURCE_DIR}/shaders/volume_demo_sky.comp.slang")
endif ()
string(APPEND _aurore_shader_dirs ", \"${CMAKE_BINARY_DIR}/editor/ui/shaders\"")
add_dependencies(aurore_shader_tests aurore_editor_ui_shaders)
if (_aurore_layout_shaders)
    aurore_compile_shaders(aurore_shader_tests SOURCES ${_aurore_layout_shaders})
    string(APPEND _aurore_shader_dirs ", \"${CMAKE_CURRENT_BINARY_DIR}/shaders\"")
endif ()
target_compile_definitions(aurore_shader_tests PRIVATE "AURORE_BUILT_SHADER_DIRS=${_aurore_shader_dirs}")
# Private headers: the process and directory layers of the host.
target_include_directories(aurore_shader_tests PRIVATE "${CMAKE_SOURCE_DIR}/engine/shader_system/src")
target_link_libraries(aurore_shader_tests PRIVATE aurore_shader_tools aurore_engine_cpu
    aurore_gpu_layout_gen_core
    aurore_compiler_options Catch2::Catch2WithMain)

# The Windows pipe and window, and what only the private classes of the Vulkan backend show, with
# hidden [gpu] cases. Portable cases never inherit these links.
if (WIN32)
    find_package(Vulkan REQUIRED)
    find_package(VulkanMemoryAllocator CONFIG REQUIRED)
    add_executable(aurore_tests
        test_automation_pipe.cpp
        test_deletion_queue.cpp
        test_gpu_timestamps.cpp
        test_upload_service.cpp
        test_vulkan_readback.cpp
        test_vulkan_translation.cpp
        test_win32_window.cpp
    )
    # The backend-specific checks include the Vulkan backend's private headers.
    target_link_libraries(aurore_tests PRIVATE aurore_engine aurore_editor_pipe Vulkan::Vulkan
        GPUOpen::VulkanMemoryAllocator aurore_compiler_options Catch2::Catch2WithMain)

endif()

# The same for the Metal backend, and its hidden [gui] window session.
if (APPLE)
    add_executable(aurore_tests
        test_metal_barriers.cpp
        test_metal_device.cpp
        test_metal_pipelines.cpp
        test_metal_resources.cpp
        test_metal_validation.cpp
        test_metal_window.cpp
        mac_window_driver.mm
    )
    set_source_files_properties(mac_window_driver.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    target_compile_definitions(aurore_tests PRIVATE AURORE_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets")
    target_include_directories(aurore_tests PRIVATE "${CMAKE_SOURCE_DIR}/engine/rhi/metal/src")
    target_include_directories(aurore_tests SYSTEM PRIVATE ${METAL_CPP_INCLUDE_DIR})
    target_link_libraries(aurore_tests PRIVATE aurore_engine "-framework AppKit"
        "-framework QuartzCore" "-framework CoreGraphics" "-framework ScreenCaptureKit"
        aurore_compiler_options Catch2::Catch2WithMain)
endif()

# The conformance suite of the public RHI (0048:T003): hidden [gpu] cases that every backend
# runs, on a real device. The native headers are shadowed, so no case can reach a backend.
add_executable(aurore_gpu_tests
    gpu_bench.cpp
    test_gpu_barriers.cpp
    test_gpu_bench.cpp
    test_gpu_bind_group.cpp
    test_gpu_clouds.cpp
    test_gpu_cover.cpp
    test_gpu_drawing.cpp
    test_gpu_exposure.cpp
    test_gpu_frame_recovery.cpp
    test_gpu_leaves.cpp
    test_gpu_lifetime.cpp
    test_gpu_light_culling.cpp
    test_gpu_particles.cpp
    test_gpu_render_graph.cpp
    test_gpu_shaders.cpp
    test_gpu_skinning.cpp
    test_gpu_textures.cpp
    test_gpu_ui_draws.cpp
    test_gpu_uploads.cpp
    test_gpu_vegetation.cpp
)
target_compile_definitions(aurore_gpu_tests PRIVATE AURORE_SHADERS_DIR="${CMAKE_SOURCE_DIR}/shaders")
target_include_directories(aurore_gpu_tests BEFORE PRIVATE "${_neutral_dir}")
# Private headers: the pipeline states of the renderer (test_gpu_shaders.cpp).
target_include_directories(aurore_gpu_tests PRIVATE "${CMAKE_SOURCE_DIR}/engine/scene_renderer/src")
target_link_libraries(aurore_gpu_tests PRIVATE aurore_engine aurore_compiler_options
    Catch2::Catch2WithMain)

# The local automation end to end (0047:T014): the real CLI against a fixture process, without the
# engine or an editor.
add_executable(aurore_automation_fixture automation_fixture.cpp)
target_link_libraries(aurore_automation_fixture PRIVATE aurore_editor_pipe aurore_compiler_options)
add_executable(aurore_automation_tests test_automation_cli.cpp)
if (APPLE)
    target_sources(aurore_automation_tests PRIVATE test_automation_socket.cpp)
endif()
add_dependencies(aurore_automation_tests aurore aurore_automation_fixture)
target_compile_definitions(aurore_automation_tests PRIVATE
    AURORE_CLI="$<TARGET_FILE:aurore>"
    AURORE_AUTOMATION_FIXTURE="$<TARGET_FILE:aurore_automation_fixture>"
    AURORE_GOLDEN_DIR="${CMAKE_SOURCE_DIR}/tests/golden")
# Private header: the process layer of the host.
target_include_directories(aurore_automation_tests PRIVATE "${CMAKE_SOURCE_DIR}/engine/shader_system/src")
target_link_libraries(aurore_automation_tests PRIVATE aurore_cli_app aurore_editor_pipe aurore_shader_tools
    aurore_engine_cpu aurore_compiler_options Catch2::Catch2WithMain)

# The editor's ImGui renderer (0047:T012), the only tests that link ImGui: draw translation and
# lifetimes on the fake device, the Inspector under a pointer, and the hidden [gpu] readback on the
# device of the host. Also the input bridge of the host (on a Mac, on SDL's dummy video driver).
add_executable(aurore_ui_tests test_editor_inspector.cpp ../editor/inspector_panel.cpp
    ../editor/inspector_animator.cpp ../editor/inspector_components.cpp ../editor/inspector_fields.cpp ../editor/inspector_material.cpp
    ../editor/inspector_terrain.cpp ../editor/inspector_vegetation.cpp
    ../editor/environment_panel.cpp ../editor/sky_panel.cpp ../editor/view_toolbar.cpp
    ../editor/gizmo.cpp ../editor/keys.cpp ../editor/hierarchy_panel.cpp test_editor_keys.cpp test_editor_hierarchy.cpp test_editor_gizmo.cpp ../editor/unsaved_prompt.cpp test_editor_unsaved_prompt.cpp ../editor/command_palette.cpp test_editor_command_palette.cpp ../editor/viewport_panel.cpp test_editor_kit.cpp test_editor_view.cpp test_editor_ui_renderer.cpp test_gpu_editor_ui.cpp)
target_link_libraries(aurore_ui_tests PRIVATE aurore_editor_core aurore_editor_kit aurore_editor_ui
    aurore_engine aurore_compiler_options Catch2::Catch2WithMain)
target_compile_definitions(aurore_ui_tests PRIVATE
    AURORE_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    AURORE_EDITOR_FONTS_DIR="${CMAKE_SOURCE_DIR}/assets/fonts")
if (APPLE)
    find_package(SDL3 CONFIG REQUIRED)
    target_sources(aurore_ui_tests PRIVATE test_imgui_platform.cpp ../editor/imgui_platform_mac.cpp)
    target_link_libraries(aurore_ui_tests PRIVATE SDL3::SDL3)
else()
    target_sources(aurore_ui_tests PRIVATE test_imgui_platform_win32.cpp ../editor/imgui_platform_win32.cpp)
endif()

# The Mac window backend, on SDL's dummy video driver: no display is needed. The hidden [gui]
# cases need a user session. The CPU tests cannot link a native window.
if (APPLE)
    add_executable(aurore_platform_tests test_sdl_events.cpp test_sdl_window.cpp
        test_mac_file_dialog.cpp mac_dialog_driver.mm)
    set_source_files_properties(mac_dialog_driver.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    # Private headers: the translation of SDL's events and the rules of the file dialogs.
    target_include_directories(aurore_platform_tests PRIVATE "${CMAKE_SOURCE_DIR}/engine/platform/mac/src")
    find_package(SDL3 CONFIG REQUIRED)
    target_link_libraries(aurore_platform_tests PRIVATE aurore_platform SDL3::Headers "-framework AppKit"
        aurore_compiler_options Catch2::Catch2WithMain)
endif()

# The asset database's tests link aurore_assets alone, so its importers and decoders provably run
# without the RHI (ADR-0045 Decision 4); Catch2 and the fixtures are the only other inputs.
add_executable(aurore_asset_tests test_asset_database.cpp test_plant_version_cache.cpp
    test_plant_versions.cpp)
target_compile_definitions(aurore_asset_tests
    PRIVATE
        AURORE_GLTF_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/gltf"
        AURORE_IMAGE_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/images"
        AURORE_SANDBOX_DIR="${CMAKE_SOURCE_DIR}/projects/Sandbox"
)
target_link_libraries(aurore_asset_tests
    PRIVATE
        aurore_assets
        aurore_compiler_options
        Catch2::Catch2WithMain
)

include(CTest)
include(Catch)
include(layering.cmake)

aurore_stage_jobs_runtime(aurore_asset_tests)
catch_discover_tests(aurore_asset_tests PROPERTIES LABELS assets)

# CTest labels per module (ADR-0039 Decision 5): each test is labelled with the
# engine modules its source file includes directly (<aurore/<module>/...>), plus
# `editor` for ../editor headers (`core` when none), so `ctest -L <module>` runs
# that slice. The labels are applied at ctest time by a generated include that
# reads the executable's XML test listing, where Catch2's filename tags (-#) name
# each test's source file; discovery and test names are unchanged.
function(aurore_discover_module_tests target)
    aurore_stage_jobs_runtime(${target})
    catch_discover_tests(${target})
    get_target_property(_aurore_test_sources ${target} SOURCES)
    set(_aurore_label_map "")
    foreach (_aurore_source IN LISTS _aurore_test_sources)
        get_filename_component(_aurore_stem "${_aurore_source}" NAME_WE)
        if (NOT _aurore_source MATCHES "\\.cpp$" OR NOT (_aurore_stem MATCHES "^test_" OR _aurore_stem STREQUAL "smoke_test"))
            continue()
        endif ()
        file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/${_aurore_source}" _aurore_includes REGEX "^#include")
        set(_aurore_labels "")
        foreach (_aurore_include IN LISTS _aurore_includes)
            if (_aurore_include MATCHES "aurore/([a-z_]+)/")
                list(APPEND _aurore_labels "${CMAKE_MATCH_1}")
            elseif (_aurore_include MATCHES "\\.\\./editor/")
                list(APPEND _aurore_labels editor)
            endif ()
        endforeach ()
        list(REMOVE_DUPLICATES _aurore_labels)
        list(SORT _aurore_labels)
        if (NOT _aurore_labels)
            set(_aurore_labels core)
        endif ()
        string(APPEND _aurore_label_map "set(_aurore_labels_${_aurore_stem} \"${_aurore_labels}\")\n")
    endforeach ()
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${target}_labels.cmake" CONTENT "${_aurore_label_map}
    execute_process(COMMAND \"$<TARGET_FILE:${target}>\" \"-#\" --list-tests --reporter xml
        OUTPUT_VARIABLE _aurore_xml RESULT_VARIABLE _aurore_result)
    if (_aurore_result EQUAL 0)
        # @AURORE_SEMICOLON@ (absent from every test name) temporarily holds
        # the semicolons of test names while the listing is split into cases.
        string(REPLACE \";\" \"@AURORE_SEMICOLON@\" _aurore_xml \"\${_aurore_xml}\")
        string(REPLACE \"<TestCase>\" \";\" _aurore_cases \"\${_aurore_xml}\")
        foreach (_aurore_case IN LISTS _aurore_cases)
            if (_aurore_case MATCHES \"<Name>([^<]*)</Name>\")
                set(_aurore_name \"\${CMAKE_MATCH_1}\")
                # Arguments expand before MATCHES runs, so the file tag is read first.
                string(REGEX MATCH \"\\\\[#([A-Za-z0-9_]+)\\\\]\" _aurore_tag \"\${_aurore_case}\")
                set(_aurore_stem \"\${CMAKE_MATCH_1}\")
                if (_aurore_tag AND DEFINED _aurore_labels_\${_aurore_stem})
                    set(_aurore_case_labels \"\${_aurore_labels_\${_aurore_stem}}\")
                    string(REPLACE \"@AURORE_SEMICOLON@\" \";\" _aurore_name \"\${_aurore_name}\")
                    string(REPLACE \"&quot;\" \"\\\"\" _aurore_name \"\${_aurore_name}\")
                    string(REPLACE \"&apos;\" \"'\" _aurore_name \"\${_aurore_name}\")
                    string(REPLACE \"&lt;\" \"<\" _aurore_name \"\${_aurore_name}\")
                    string(REPLACE \"&gt;\" \">\" _aurore_name \"\${_aurore_name}\")
                    string(REPLACE \"&amp;\" \"&\" _aurore_name \"\${_aurore_name}\")
                    set_tests_properties(\"\${_aurore_name}\" PROPERTIES LABELS \"\${_aurore_case_labels}\")
                endif ()
            endif ()
        endforeach ()
    endif ()
    ")
    set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${CMAKE_CURRENT_BINARY_DIR}/${target}_labels.cmake")
endfunction()

aurore_discover_module_tests(aurore_cpu_tests)
aurore_discover_module_tests(aurore_shader_tests)
aurore_discover_module_tests(aurore_automation_tests)
aurore_discover_module_tests(aurore_tests)
aurore_discover_module_tests(aurore_gpu_tests)
aurore_discover_module_tests(aurore_ui_tests)
if (TARGET aurore_platform_tests)
    aurore_discover_module_tests(aurore_platform_tests)
endif()
if (TARGET mac_platform_demo)
    # A real AppKit window, never shown.
    add_test(NAME mac_platform_demo COMMAND mac_platform_demo --hidden --frames 5)
    set_tests_properties(mac_platform_demo PROPERTIES LABELS platform)
endif()
