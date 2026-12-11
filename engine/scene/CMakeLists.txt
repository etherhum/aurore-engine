find_package(nlohmann_json CONFIG REQUIRED)

add_library(aurore_scene STATIC
    src/scene_module.cpp
    src/environment_settings.cpp
    src/sky_settings.cpp
    src/fog_settings.cpp
    src/wind_settings.cpp
    src/scene_migration.cpp
    src/world_transform.cpp
    src/component_serialization.cpp
    src/physics_eligibility.cpp
    src/camera_eligibility.cpp
    src/terrain.cpp
    src/terrain_serialization.cpp
    src/vegetation.cpp
    src/vegetation_serialization.cpp
    src/vegetation_scatter.cpp
    src/scene.cpp
)

target_include_directories(aurore_scene
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_scene
    PUBLIC
        aurore_core
        aurore_ecs
        nlohmann_json::nlohmann_json
)

target_compile_features(aurore_scene PUBLIC cxx_std_23)
target_link_libraries(aurore_scene PRIVATE aurore_compiler_options)
