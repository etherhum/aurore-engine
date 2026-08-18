add_library(aurore_platform STATIC
    src/win32_window.cpp
)

target_include_directories(aurore_platform
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_platform
    PUBLIC
        aurore_core
    PRIVATE
        user32
        gdi32
)

target_compile_features(aurore_platform PUBLIC cxx_std_23)
target_link_libraries(aurore_platform PRIVATE aurore_compiler_options)
