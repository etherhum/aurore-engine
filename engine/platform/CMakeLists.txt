add_library(aurore_platform_common STATIC src/file_dialog_args.cpp)
target_include_directories(aurore_platform_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(aurore_platform_common PUBLIC aurore_core PRIVATE aurore_compiler_options)

if (NOT WIN32)
    return()
endif()

# GameInput (vcpkg `gameinput`, ADR-0027 section 2): gamepads only, linked
# privately and used only by src/win32_gamepad.cpp; no GameInput type appears
# in a public header.
find_package(gameinput CONFIG REQUIRED)

add_library(aurore_platform STATIC
    src/win32_window.cpp
    src/win32_gamepad.cpp
    src/win32_file_dialog.cpp
)

target_include_directories(aurore_platform
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(aurore_platform
    PUBLIC
        aurore_platform_common
    PRIVATE
        user32
        gdi32
        ole32
        shell32
        Microsoft::GameInput
)

target_compile_features(aurore_platform PUBLIC cxx_std_23)
target_link_libraries(aurore_platform PRIVATE aurore_compiler_options)
