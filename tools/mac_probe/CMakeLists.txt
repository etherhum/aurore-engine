# Native bootstrap probe for Apple Silicon (0047:T003). A project of its own: it resolves the
# repository's vcpkg manifest and runs before the engine itself configures on macOS (0047:T004).
# Run it with scripts/bootstrap_mac.sh probe.
cmake_minimum_required(VERSION 3.28)

# Refuse a wrong target before project(), which makes vcpkg install the manifest.
if (NOT CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    message(FATAL_ERROR "The Mac probe needs macOS, not ${CMAKE_HOST_SYSTEM_NAME}.")
endif()
if (NOT VCPKG_TARGET_TRIPLET STREQUAL "arm64-osx" OR NOT VCPKG_HOST_TRIPLET STREQUAL "arm64-osx")
    message(FATAL_ERROR "The Mac probe needs the arm64-osx target and host triplets, not "
        "'${VCPKG_TARGET_TRIPLET}' and '${VCPKG_HOST_TRIPLET}'.")
endif()
if (NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    message(FATAL_ERROR "The Mac probe builds arm64 only, not '${CMAKE_OSX_ARCHITECTURES}'.")
endif()

project(AuroreMacProbe LANGUAGES C CXX)

if (NOT CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
    message(FATAL_ERROR "ADR-0047 requires AppleClang, not ${CMAKE_CXX_COMPILER_ID}.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

find_package(Threads REQUIRED)
find_package(enkiTS CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(imguizmo CONFIG REQUIRED)
find_package(Jolt CONFIG REQUIRED)
find_package(mikktspace CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_path(TINYGLTF_INCLUDE_DIR tiny_gltf.h REQUIRED)
find_path(METAL_CPP_INCLUDE_DIR Metal/Metal.hpp PATH_SUFFIXES metal-cpp REQUIRED)

add_executable(aurore_mac_probe language.cpp ports.cpp main.cpp)
target_compile_options(aurore_mac_probe PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_include_directories(aurore_mac_probe SYSTEM PRIVATE
    ${Stb_INCLUDE_DIR} ${TINYGLTF_INCLUDE_DIR})
target_link_libraries(aurore_mac_probe PRIVATE
    enkiTS::enkiTS
    glm::glm
    imgui::imgui
    imguizmo::imguizmo
    Jolt::Jolt
    mikktspace::mikktspace
    nlohmann_json::nlohmann_json
    SDL3::SDL3
    spdlog::spdlog
    Threads::Threads
)

# Metal 4's conventions (0048:T004). It needs a real GPU, so the bootstrap only builds it.
add_executable(aurore_metal_probe
    metal_gpu.cpp metal_clip_space.cpp metal_binding.cpp metal_memory.cpp metal_main.cpp)
target_compile_options(aurore_metal_probe PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_include_directories(aurore_metal_probe SYSTEM PRIVATE ${METAL_CPP_INCLUDE_DIR})
target_link_libraries(aurore_metal_probe PRIVATE "-framework Foundation" "-framework Metal")
