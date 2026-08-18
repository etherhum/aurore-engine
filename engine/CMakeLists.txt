# Aurore engine core library.
#
# This is currently an empty placeholder target (Milestone M0). Real
# sources are added starting with Milestone M1 (Platform Layer) per
# PROJECT_STATUS.md / MILESTONES.md.

add_library(aurore_engine STATIC
    src/placeholder.cpp
)

target_include_directories(aurore_engine
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(aurore_engine PUBLIC cxx_std_23)
target_link_libraries(aurore_engine PRIVATE aurore_compiler_options)
