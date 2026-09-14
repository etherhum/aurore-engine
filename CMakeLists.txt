cmake_minimum_required(VERSION 3.28)

project(Aurore
    VERSION 0.1.0
    DESCRIPTION "Aurore Engine"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Enable the (preview) C++23 switch on MSVC; Clang uses -std=c++23 via
# CMAKE_CXX_STANDARD above.
# Aurore's own compiler warning policy. Applied only to our own targets
# (see engine/CMakeLists.txt, tests/CMakeLists.txt) - NOT globally, so that
# third-party dependencies pulled in via FetchContent/vcpkg are not built
# under our strict warnings-as-errors policy.
add_library(aurore_compiler_options INTERFACE)

if (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(aurore_compiler_options INTERFACE /std:c++23preview /permissive- /W4 /WX /MP)
elseif (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    if (MSVC)
        # clang-cl (MSVC-compatible driver): -Wall here maps to clang-cl's
        # very noisy /Wall-equivalent set (padding, unsafe-buffer-usage,
        # etc.), not clang's reasonable -Wall. Use /W4 like real MSVC
        # instead, and skip MSVC-only /std/MP switches clang-cl rejects.
        target_compile_options(aurore_compiler_options INTERFACE /W4 /WX)
    else()
        target_compile_options(aurore_compiler_options INTERFACE -Wall -Wextra -Wpedantic -Werror)
    endif()
else()
    target_compile_options(aurore_compiler_options INTERFACE -Wall -Wextra -Wpedantic -Werror)
endif()

option(AURORE_BUILD_TESTS "Build Aurore test suite" ON)
option(AURORE_BUILD_SAMPLES "Build Aurore sample applications" ON)
option(AURORE_BUILD_BENCHMARKS "Build Aurore benchmark executables" ON)
option(AURORE_BUILD_EDITOR "Build the Aurore editor" ON)

include(cmake/AuroreShaders.cmake)

# Module stubs. Each currently builds an empty placeholder target; real
# sources are added milestone by milestone (see PROJECT_STATUS.md).
add_subdirectory(engine)

if (AURORE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if (AURORE_BUILD_SAMPLES)
    add_subdirectory(samples)
endif()

if (AURORE_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

if (AURORE_BUILD_EDITOR)
    add_subdirectory(editor)
endif()
