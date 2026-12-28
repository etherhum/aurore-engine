# engine/simulation - runtime systems that drive scene entities (ADR-0026 section 1; the character
# system of ADR-0028 section 3, the camera system of ADR-0029 section 2) and the simulation tick clock (ADR-0027 section 5). Links ecs, world, physics, input and animation only: no
# editor, ImGui or renderer concept.

add_library(aurore_simulation STATIC
    src/animation_states.cpp
    src/camera_system.cpp
    src/character_system.cpp
    src/display_poses.cpp
    src/physics_sync.cpp
    src/tick_clock.cpp
)

target_include_directories(aurore_simulation
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_simulation
    PUBLIC
        aurore_animation
        aurore_ecs
        aurore_world
        aurore_physics
        aurore_input
)

target_compile_features(aurore_simulation PUBLIC cxx_std_23)
target_link_libraries(aurore_simulation PRIVATE aurore_compiler_options)
