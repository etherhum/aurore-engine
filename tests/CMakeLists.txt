include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

FetchContent_Declare(
    catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG        v3.7.1
)
FetchContent_MakeAvailable(catch2)

add_executable(aurore_tests
    smoke_test.cpp
    test_frame_allocator.cpp
    test_tracked_allocator.cpp
    test_job_system.cpp
    test_input.cpp
    test_rhi_types.cpp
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
    test_shadow_cascade_data.cpp
    test_cascade_math.cpp
    test_cascade_view_projection.cpp
    test_entity.cpp
    test_sparse_set.cpp
    test_registry.cpp
    test_view.cpp
    test_components.cpp
    test_deferred_destruction.cpp
    test_scene_hierarchy.cpp
    test_world_transform.cpp
    test_component_serialization.cpp
    test_scene_save_load.cpp
    test_asset_id.cpp
    test_asset_metadata.cpp
)

target_compile_definitions(aurore_tests
    PRIVATE
        AURORE_SHADER_SYSTEM_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/engine/shader_system/tests/fixtures"
        AURORE_SHADERS_DIR="${CMAKE_SOURCE_DIR}/shaders"
        AURORE_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
)

target_link_libraries(aurore_tests
    PRIVATE
        aurore_engine
        aurore_compiler_options
        Catch2::Catch2WithMain
)

include(CTest)
include(Catch)
catch_discover_tests(aurore_tests)
