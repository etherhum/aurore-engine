add_library(aurore_animation STATIC
    src/bounds.cpp
    src/character_motion.cpp
    src/locomotion.cpp
    src/sampling.cpp
    src/skeleton.cpp
)

target_include_directories(aurore_animation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(aurore_animation
    PUBLIC
        aurore_core
    PRIVATE
        aurore_compiler_options
)
target_compile_features(aurore_animation PUBLIC cxx_std_23)
