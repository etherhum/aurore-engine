# engine/simulation - runtime systems that drive scene entities (ADR-0026 section 1).
# Links ecs, scene and physics only: no editor, ImGui or renderer concept.

add_library(aurore_simulation STATIC
    src/physics_sync.cpp
)

target_include_directories(aurore_simulation
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_simulation
    PUBLIC
        aurore_ecs
        aurore_scene
        aurore_physics
)

target_compile_features(aurore_simulation PUBLIC cxx_std_23)
target_link_libraries(aurore_simulation PRIVATE aurore_compiler_options)
