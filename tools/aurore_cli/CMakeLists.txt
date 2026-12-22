find_package(nlohmann_json CONFIG REQUIRED)
find_package(Stb REQUIRED)

# Keep the client and the fixture tests independent of the renderer and editor process.
add_library(aurore_cli_core STATIC golden_diff.cpp cli.cpp mcp_stdio.cpp mcp_tools.cpp mcp_capture.cpp)
target_link_libraries(aurore_cli_core PUBLIC nlohmann_json::nlohmann_json PRIVATE aurore_compiler_options)
if (WIN32)
    target_link_libraries(aurore_cli_core PRIVATE advapi32)
endif()

# The whole tool behind main, with the endpoint and processes of the host.
if (APPLE)
    set(_host mac)
else()
    set(_host win32)
endif()
add_library(aurore_cli_app STATIC dispatch.cpp golden.cpp host_${_host}.cpp pipe_client.cpp
    pipe_client_${_host}.cpp)
target_include_directories(aurore_cli_app SYSTEM PRIVATE ${Stb_INCLUDE_DIR})
target_link_libraries(aurore_cli_app PUBLIC aurore_cli_core PRIVATE aurore_compiler_options)
if (APPLE)
    target_link_libraries(aurore_cli_app PUBLIC aurore_automation_socket)
endif()

add_executable(aurore main_${_host}.cpp)
target_link_libraries(aurore PRIVATE aurore_cli_app aurore_compiler_options)
