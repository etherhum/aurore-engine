find_package(nlohmann_json CONFIG REQUIRED)

# Keep the client and the fixture tests independent of the renderer and editor process.
add_library(aurore_cli_core STATIC golden_diff.cpp cli.cpp mcp_stdio.cpp mcp_tools.cpp mcp_capture.cpp)
target_link_libraries(aurore_cli_core PUBLIC nlohmann_json::nlohmann_json PRIVATE aurore_compiler_options)
if (WIN32)
    target_link_libraries(aurore_cli_core PRIVATE advapi32)
endif()

if (WIN32 AND AURORE_BUILD_EDITOR)
    find_package(Stb REQUIRED)
    add_executable(aurore main.cpp pipe_client.cpp golden.cpp)
    target_include_directories(aurore SYSTEM PRIVATE ${Stb_INCLUDE_DIR})
    target_link_libraries(aurore PRIVATE aurore_cli_core aurore_compiler_options)
endif()
