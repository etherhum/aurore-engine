add_library(aurore_world STATIC
    src/fields.cpp
    src/hierarchy.cpp
    src/world_transform.cpp
    src/physics_eligibility.cpp
    src/camera_eligibility.cpp
    src/terrain.cpp
    src/vegetation.cpp
    src/time_of_day.cpp
    src/weather.cpp
)

target_include_directories(aurore_world PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(aurore_world
    PUBLIC
        aurore_core
        aurore_ecs
        aurore_physics_types
    PRIVATE
        aurore_compiler_options
)
target_compile_features(aurore_world PUBLIC cxx_std_23)
