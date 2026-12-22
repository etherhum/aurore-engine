# The portable part: SDK-free contracts, the shared event rules and dialog arguments.
add_library(aurore_platform_common STATIC src/file_dialog_args.cpp src/window_events.cpp)
target_include_directories(aurore_platform_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(aurore_platform_common PUBLIC aurore_core PRIVATE aurore_compiler_options)

# The Mac backend (ADR-0047 Decision 2): SDL3 for the window, input and gamepads, AppKit for the
# file dialogs, both linked privately.
# mac/include holds its private tool hook (sdl_ui_hook.hpp), as win32/include does on Windows.
if (APPLE)
    find_package(SDL3 CONFIG REQUIRED)
    add_library(aurore_platform STATIC
        mac/src/sdl_window.cpp
        mac/src/sdl_events.cpp
        mac/src/sdl_gamepad.cpp
        mac/src/file_dialog.mm
        mac/src/file_dialog_rules.cpp
    )
    set_source_files_properties(mac/src/file_dialog.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    target_include_directories(aurore_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/mac/include)
    target_link_libraries(aurore_platform
        PUBLIC aurore_platform_common
        PRIVATE SDL3::SDL3 "-framework AppKit" aurore_compiler_options)
endif()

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

# win32/include holds the Windows backend's private tool hook (win32_ui_hook.hpp); only
# targets that link this Windows backend see it, never the portable CPU targets.
target_include_directories(aurore_platform
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/win32/include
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
