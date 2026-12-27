find_package(nlohmann_json CONFIG REQUIRED)

add_library(aurore_scene_io STATIC
    src/sidecars.cpp
    src/environment_settings.cpp
    src/sky_settings.cpp
    src/fog_settings.cpp
    src/wind_settings.cpp
    src/cloud_settings.cpp
    src/particle_settings.cpp
    src/weather.cpp
    src/scene_migration.cpp
    src/component_serialization.cpp
    src/terrain_serialization.cpp
    src/vegetation_serialization.cpp
    src/scene.cpp
)

target_include_directories(aurore_scene_io
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_scene_io
    PUBLIC
        aurore_core
        aurore_ecs
        aurore_world
        nlohmann_json::nlohmann_json
)

target_compile_features(aurore_scene_io PUBLIC cxx_std_23)
target_link_libraries(aurore_scene_io PRIVATE aurore_compiler_options)
