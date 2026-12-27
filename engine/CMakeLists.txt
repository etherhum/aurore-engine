# Aurore engine modules.
#
# Milestone M1 (Platform Layer): aurore_core (logging, allocators, job
# system) and aurore_platform (window, input, application loop). See
# .specify/specs/0001-platform-layer/ for the spec/plan/tasks behind this
# structure.

# The engine core: simulation and data, without a GPU, a shader or a native window.
add_subdirectory(core)
add_subdirectory(physics)
add_subdirectory(platform)
add_subdirectory(input)
add_subdirectory(stb_image)
add_subdirectory(animation)
add_subdirectory(assets)
add_subdirectory(ecs)
add_subdirectory(world)
add_subdirectory(procedural)
add_subdirectory(scene_io)
add_subdirectory(simulation)

add_library(aurore_engine_core INTERFACE)
target_link_libraries(aurore_engine_core INTERFACE aurore_core aurore_animation aurore_physics aurore_platform_common aurore_input aurore_assets aurore_ecs aurore_world aurore_procedural aurore_scene_io aurore_simulation)

add_subdirectory(gpu_layouts)
add_subdirectory(rhi)
add_subdirectory(render_graph)
add_subdirectory(shader_system)
add_subdirectory(materials)
add_subdirectory(lighting)
add_subdirectory(shadows)
add_subdirectory(scene_renderer)
add_subdirectory(residency)

# CPU consumers use the contracts without native windows or a device implementation.
add_library(aurore_engine_cpu INTERFACE)
target_link_libraries(aurore_engine_cpu INTERFACE aurore_engine_core aurore_gpu_layouts aurore_rhi aurore_render_graph aurore_shader_system aurore_materials aurore_lighting aurore_shadows aurore_scene_renderer aurore_residency)

# The whole engine of a host, with its window and its graphics backend.
add_library(aurore_engine INTERFACE)
target_link_libraries(aurore_engine INTERFACE aurore_engine_cpu)
if (WIN32)
    target_link_libraries(aurore_engine INTERFACE aurore_platform aurore_rhi_vulkan aurore_shader_tools)
elseif (APPLE)
    target_link_libraries(aurore_engine INTERFACE aurore_platform aurore_rhi_metal aurore_shader_tools)
endif()
