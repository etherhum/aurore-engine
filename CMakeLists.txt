cmake_minimum_required(VERSION 3.28)

# The project does not use C++20 named modules; skip CMake's per-source module
# dependency scan (one extra compiler invocation per translation unit).
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

# A compiler cache (sccache, requested with CMAKE_CXX_COMPILER_LAUNCHER) cannot
# cache /Zi objects that share one PDB: embed debug info in the objects (/Z7).
# The linker still produces the executable's PDB.
if (CMAKE_CXX_COMPILER_LAUNCHER MATCHES "sccache")
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
endif()

# vcpkg installs dependencies inside project(); select Jolt's ASan compiler
# first so its ABI-tracked per-port build matches the instrumented consumer.
if (AURORE_ENABLE_ASAN AND CMAKE_HOST_WIN32)
    find_program(_aurore_jolt_asan_compiler NAMES "${CMAKE_CXX_COMPILER}" NO_CACHE REQUIRED)
    set(ENV{AURORE_JOLT_ASAN_COMPILER} "${_aurore_jolt_asan_compiler}")
    get_filename_component(_aurore_vcpkg_buildsystems "${CMAKE_TOOLCHAIN_FILE}" DIRECTORY)
    get_filename_component(_aurore_jolt_vcpkg_root "${_aurore_vcpkg_buildsystems}/../.." ABSOLUTE)
    set(ENV{AURORE_JOLT_VCPKG_ROOT} "${_aurore_jolt_vcpkg_root}")
endif()

project(Aurore
    VERSION 0.1.0
    DESCRIPTION "Aurore Engine"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# CMake's MSVC C++23 mapping still uses c++latest; select the project's
# approved preview mode once, instead of adding a conflicting /std option.
if (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    set(CMAKE_CXX23_STANDARD_COMPILE_OPTION "/std:c++23preview")
    set(CMAKE_CXX23_EXTENSION_COMPILE_OPTION "/std:c++23preview")
endif()
# AppKit code of the Mac platform backend (engine/platform/mac).
if (APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 23)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set(CMAKE_OBJCXX_EXTENSIONS OFF)
endif()

# Aurore's own compiler warning policy. Applied only to our own targets
# (see engine/CMakeLists.txt, tests/CMakeLists.txt) - NOT globally, so that
# third-party dependencies pulled in via FetchContent/vcpkg are not built
# under our strict warnings-as-errors policy.
add_library(aurore_compiler_options INTERFACE)

if (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(aurore_compiler_options INTERFACE /permissive- /W4 /WX /MP /utf-8)
elseif (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    if (MSVC)
        # clang-cl (MSVC-compatible driver): -Wall here maps to clang-cl's
        # very noisy /Wall-equivalent set (padding, unsafe-buffer-usage,
        # etc.), not clang's reasonable -Wall. Use /W4 like real MSVC
        # instead, and skip MSVC-only /std/MP switches clang-cl rejects.
        target_compile_options(aurore_compiler_options INTERFACE /W4 /WX /utf-8)
    else()
        # arm64 would fuse a * b + c into one rounding, which the x64 builds do not: the same seed
        # must give the same scene on both hosts.
        target_compile_options(aurore_compiler_options INTERFACE -Wall -Wextra -Wpedantic -Werror
            -ffp-contract=off)
    endif()
else()
    target_compile_options(aurore_compiler_options INTERFACE -Wall -Wextra -Wpedantic -Werror)
endif()

option(AURORE_BUILD_TESTS "Build Aurore test suite" ON)
option(AURORE_BUILD_SAMPLES "Build Aurore sample applications" ON)
option(AURORE_BUILD_BENCHMARKS "Build Aurore benchmark executables" ON)
option(AURORE_BUILD_EDITOR "Build the Aurore editor" ON)

if (APPLE)
    if (NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64" OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
        message(FATAL_ERROR "macOS needs a native arm64 AppleClang build (ADR-0047), not "
            "${CMAKE_CXX_COMPILER_ID} for ${CMAKE_SYSTEM_PROCESSOR}. See docs/setup/macos.md.")
    endif()
endif()

# Sanitizers are opt-in Debug gates: ASan or UBSan with Windows x64 clang-cl, ASan on macOS.
# Keep instrumentation on project targets and ASan-compatible static Jolt.
option(AURORE_ENABLE_ASAN "Enable AddressSanitizer on project targets" OFF)
option(AURORE_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer on project targets" OFF)

if (APPLE AND (AURORE_ENABLE_ASAN OR AURORE_ENABLE_UBSAN))
    if (AURORE_ENABLE_UBSAN OR NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        message(FATAL_ERROR "macOS has one sanitizer build, ASan in Debug: use the macos-asan preset.")
    endif()
    target_compile_options(aurore_compiler_options INTERFACE -fsanitize=address -fno-omit-frame-pointer)
    target_link_options(aurore_compiler_options INTERFACE -fsanitize=address)
elseif (AURORE_ENABLE_ASAN OR AURORE_ENABLE_UBSAN)
    if (NOT WIN32 OR NOT MSVC OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang"
        OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        message(FATAL_ERROR "Aurore sanitizer presets require Windows x64 clang-cl in Debug.")
    endif()
    if (AURORE_ENABLE_ASAN AND AURORE_ENABLE_UBSAN)
        message(FATAL_ERROR "Run the separate clang-asan and clang-ubsan presets.")
    endif()
    if (NOT CMAKE_MSVC_RUNTIME_LIBRARY STREQUAL "MultiThreadedDLL"
        OR NOT CMAKE_MAP_IMPORTED_CONFIG_DEBUG MATCHES "^Release(;|$)")
        message(FATAL_ERROR "LLVM Windows sanitizer runtimes require /MD and Release-compatible imported libraries. Use the sanitizer presets.")
    endif()

    execute_process(
        COMMAND "${CMAKE_CXX_COMPILER}" /clang:-print-resource-dir
        RESULT_VARIABLE _aurore_resource_result
        OUTPUT_VARIABLE _aurore_resource_dir
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    if (NOT _aurore_resource_result EQUAL 0 OR NOT _aurore_resource_dir)
        message(FATAL_ERROR "Could not locate clang-cl's sanitizer runtime resource directory.")
    endif()
    file(TO_CMAKE_PATH "${_aurore_resource_dir}/lib/windows" _aurore_runtime_dir)
    target_link_directories(aurore_compiler_options INTERFACE "${_aurore_runtime_dir}")
    target_compile_options(aurore_compiler_options INTERFACE /clang:-fno-omit-frame-pointer)

    if (AURORE_ENABLE_ASAN)
        foreach (_runtime asan_dynamic asan_dynamic_runtime_thunk)
            if (NOT EXISTS "${_aurore_runtime_dir}/clang_rt.${_runtime}-x86_64.lib")
                message(FATAL_ERROR "Missing clang-cl ASan runtime: ${_runtime}. Install the full LLVM toolchain.")
            endif()
        endforeach()
        if (NOT EXISTS "${_aurore_runtime_dir}/clang_rt.asan_dynamic-x86_64.dll")
            message(FATAL_ERROR "Missing clang-cl ASan runtime DLL. Install the full LLVM toolchain.")
        endif()
        target_compile_options(aurore_compiler_options INTERFACE -fsanitize=address)
        # CMake invokes the COFF linker (link.exe or lld-link), not clang-cl;
        # reproduce LLVM's dynamic-CRT ASan link policy explicitly.
        target_link_libraries(aurore_compiler_options INTERFACE
            "${_aurore_runtime_dir}/clang_rt.asan_dynamic-x86_64.lib")
        target_link_options(aurore_compiler_options INTERFACE
            /INCREMENTAL:NO /INFERASANLIBS:NO /INCLUDE:__asan_seh_interceptor
            "/WHOLEARCHIVE:${_aurore_runtime_dir}/clang_rt.asan_dynamic_runtime_thunk-x86_64.lib")
    else()
        foreach (_runtime ubsan_standalone)
            if (NOT EXISTS "${_aurore_runtime_dir}/clang_rt.${_runtime}-x86_64.lib")
                message(FATAL_ERROR "Missing clang-cl UBSan runtime: ${_runtime}. Install the full LLVM toolchain.")
            endif()
        endforeach()
        # undefined excludes vptr; its complete runtime is the standalone
        # library. Do not autolink the unused C++ vptr runtime, whose installed
        # Windows archive has an incompatible static-CRT ABI.
        target_compile_options(aurore_compiler_options INTERFACE
            -fsanitize=undefined -fno-sanitize-recover=undefined
            /clang:-fno-rtlib-defaultlib)
        target_link_libraries(aurore_compiler_options INTERFACE
            "${_aurore_runtime_dir}/clang_rt.ubsan_standalone-x86_64.lib")
    endif()
endif()

include(cmake/AuroreShaders.cmake)

# The build tool behind engine/gpu_layouts.
add_subdirectory(tools/gpu_layout_gen)

# Concrete engine modules and the consumer umbrella target.
find_package(enkiTS CONFIG REQUIRED)
# meshoptimizer (0050:T001, ADR-0053, human-approved 2026-12-24): MIT, linked only by aurore_assets.
find_package(meshoptimizer CONFIG REQUIRED)

# vcpkg app-local picks debug/bin for Debug even when the sanitizer presets
# map imports to Release (/MD). The DLLs of enkiTS and of meshoptimizer have the same name in both.
function(aurore_stage_jobs_runtime target)
    if (WIN32 AND (AURORE_ENABLE_ASAN OR AURORE_ENABLE_UBSAN))
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:enkiTS::enkiTS>" "$<TARGET_FILE:meshoptimizer::meshoptimizer>"
                "$<TARGET_FILE_DIR:${target}>"
            VERBATIM)
    endif()
endfunction()

add_subdirectory(engine)

if (AURORE_BUILD_EDITOR OR AURORE_BUILD_TESTS)
    add_subdirectory(tools/aurore_cli)
endif()

if (AURORE_BUILD_SAMPLES)
    add_subdirectory(samples)
endif()

if (AURORE_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

# The editor directory also defines the automation endpoint and aurore_editor_core, the editor's
# ImGui-free logic that the tests link (0041:T001); the executable itself needs AURORE_BUILD_EDITOR.
if (AURORE_BUILD_EDITOR OR AURORE_BUILD_TESTS)
    add_subdirectory(editor)
endif()

# Inspect the complete link graph, including editor logic and test consumers.
if (AURORE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
